/* MEDIUM inventory tests (INVENTORY slot: ItemStack, Inventory, McInventory,
 * clientbound packets).
 *
 * Every expected value that comes from Mojang code sits between a
 * "BEGIN GENERATED expected" and an "END GENERATED expected" line, written by
 * tools/unit_oracle/inventory/run.sh: it runs the 26.3 Mojang code
 * (ItemStack.OPTIONAL_STREAM_CODEC, ItemStack.split / copyWithCount /
 * isSameItemSameComponents / matches, Inventory, InventoryMenu, MerchantMenu,
 * ItemCooldowns, Identifier.parse, ClientRecipeContainer,
 * RegistryDataCollector, Enchantment.modifyTridentSpinAttackStrength and the
 * STREAM_CODEC of each clientbound packet, handled as ClientPacketListener
 * handles it) against the vanilla registries, and `run.sh --check` compares
 * the regions with a fresh run. The malformed bodies the test makes up are
 * in the regions too, with the outcome Mojang's code gives them. Outside the
 * regions the test checks the C API itself: argument checks, NULL results,
 * the packet sink and how stacks are stored.
 *
 * The slots this one calls (HASH component codecs, ITEMDATA prototypes,
 * MENUS-A menus, GAMEMODE) are detected at run time: a group of checks that
 * needs one that is a stub reports SKIP, and MC_INVENTORY_REQUIRE_SLOTS=1
 * (make test-medium-inventory, make test-sanitize) turns that SKIP into a
 * failure.
 *
 * The test includes api.c to reach the static internals and is not linked
 * with a second copy (Makefile), so it needs no shadow defines. */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium inventory (MEDIUM unavailable on this target)");
    return 0;
}

#else

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [ids] ---- */
/* 26.3 item registry ids (BuiltInRegistries.ITEM.getId) */
#define ID_AIR 0
#define ID_STONE 1
#define ID_GRANITE 2
#define ID_DIRT 55
#define ID_OAK_PLANKS 63
#define ID_OAK_LOG 163
#define ID_STONE_SLAB 355
#define ID_CARVED_PUMPKIN 431
#define ID_SADDLE 949
#define ID_ELYTRA 974
#define ID_WOLF_ARMOR 1004
#define ID_EMERALD 1013
#define ID_DIAMOND_SWORD 1050
#define ID_BREAD 1067
#define ID_NETHERITE_BOOTS 1095
#define ID_ENDER_PEARL 1265
#define ID_SHIELD 1446
#define ID_TRIDENT 1483
/* InventoryMenu: its containerId, slots.size() and number of DataSlots */
#define INV_INVENTORY_MENU_ID 0
#define INV_INVENTORY_MENU_SLOTS 46
#define INV_INVENTORY_MENU_DATA_SLOTS 0
/* ---- END GENERATED expected ---- */

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

/* a packet body of the generated regions and the error mc777_inv_apply_packet
 * (or mc777_inv_apply_configuration_packet) reports for it, MC_ERROR_NONE
 * when it is applied */
typedef struct {
    const char *hex;
    McErrorCode result;
} InvPacket;

/* mc777_inv_tag_contains(registry, tag, id) and its expected answer */
typedef struct {
    const char *registry, *tag;
    int32_t id;
    bool contains;
} InvTagQuery;

/* the fields of one Mc777MerchantOffer; result is the
 * ItemStack.OPTIONAL_STREAM_CODEC hex of the result stack */
typedef struct {
    int32_t cost_a_item, cost_a_count;
    bool has_cost_b;
    int32_t cost_b_item, cost_b_count;
    const char *result;
    int32_t uses, max_uses, xp, special_price_diff, demand;
    uint32_t price_multiplier_bits;
    bool out_of_stock;
} InvOffer;

static int failures = 0;
static int checks = 0;
static int skipped = 0;
static bool hash_ok = false;     /* HASH component codecs are implemented */
static bool itemdata_ok = false; /* ITEMDATA tables are generated */
static bool menus_ok = false;    /* MENUS-A builds the InventoryMenu */
static bool gm_ok = false;       /* GAMEMODE closes containers */

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL medium inventory: %s\n", what);
        failures++;
    }
}

/* MC_INVENTORY_REQUIRE_SLOTS=1 (set by make test-medium-inventory and the
 * sanitizer suite): every slot is implemented, so a group that finds one of
 * them still a stub fails instead of being skipped. */
static void skip(const char *what, const char *needs)
{
    const char *require = getenv("MC_INVENTORY_REQUIRE_SLOTS");
    skipped++;
    printf("SKIP medium inventory: %s (needs %s)\n", what, needs);
    if (require != NULL && strcmp(require, "1") == 0) {
        fprintf(stderr, "FAIL medium inventory: %s skipped under "
            "MC_INVENTORY_REQUIRE_SLOTS=1 (%s is a stub)\n", what, needs);
        failures++;
    }
}

static int nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* hex text to bytes (aborts the test on malformed text) */
static size_t unhex(const char *hex, unsigned char *out, size_t capacity)
{
    const size_t length = strlen(hex) / 2U;
    if (length > capacity || strlen(hex) % 2U != 0U) {
        fprintf(stderr, "bad hex fixture %s\n", hex);
        exit(2);
    }
    for (size_t i = 0U; i < length; i++) {
        const int high = nibble(hex[2U * i]), low = nibble(hex[2U * i + 1U]);
        if (high < 0 || low < 0) {
            fprintf(stderr, "bad hex fixture %s\n", hex);
            exit(2);
        }
        out[i] = (unsigned char)(high * 16 + low);
    }
    return length;
}

static uint32_t float_bits(float value)
{
    uint32_t bits = 0U;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/* ItemStack.OPTIONAL_STREAM_CODEC / OPTIONAL_UNTRUSTED_STREAM_CODEC as hex */
static const char *stack_hex(const McItemStack *stack, bool untrusted)
{
    static char text[1024];
    unsigned char storage[480];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    const bool ok = untrusted ? mc777_stack_write_untrusted(stack, &packet)
                              : mc777_stack_write(stack, &packet);
    if (!ok) return "<write failed>";
    for (size_t i = 0U; i < packet.length; i++) {
        snprintf(text + 2U * i, 3U, "%02x", (unsigned int)storage[i]);
    }
    text[2U * packet.length] = '\0';
    return text;
}

/* mc777_stack_read of a hex fixture; *left receives the unread bytes */
static bool read_hex(McItemStack *stack, const char *hex, McError *error,
    size_t *left)
{
    unsigned char bytes[512];
    const size_t size = unhex(hex, bytes, sizeof(bytes));
    McReader reader;
    mc_reader_init(&reader, bytes, size);
    const bool ok = mc777_stack_read(stack, &reader, error);
    if (left != NULL) *left = mc_reader_remaining(&reader);
    return ok;
}

/* an owned patch attached to a stack without decoding it (stored form) */
static void attach_patch(McItemStack *stack, int32_t item_id, int32_t count,
    const char *patch_hex)
{
    unsigned char bytes[256];
    const size_t size = unhex(patch_hex, bytes, sizeof(bytes));
    mc777_stack_clear(stack);
    stack->item_id = item_id;
    stack->count = count;
    stack->components = malloc(size);
    if (stack->components == NULL) exit(2);
    memcpy(stack->components, bytes, size);
    stack->components_size = size;
}

static McErrorCode apply_hex(McInventory *inventory, int32_t packet_id,
    const char *hex)
{
    static unsigned char bytes[4096];
    const size_t size = unhex(hex, bytes, sizeof(bytes));
    McError error;
    memset(&error, 0, sizeof(error));
    if (mc777_inv_apply_packet(inventory, packet_id, bytes, size, &error)) {
        return MC_ERROR_NONE;
    }
    return error.code != MC_ERROR_NONE ? error.code : MC_ERROR_INTERNAL;
}

static McErrorCode apply_config_hex(McInventory *inventory, int32_t packet_id,
    const char *hex)
{
    static unsigned char bytes[4096];
    const size_t size = unhex(hex, bytes, sizeof(bytes));
    McError error;
    memset(&error, 0, sizeof(error));
    if (mc777_inv_apply_configuration_packet(inventory, packet_id, bytes, size,
            &error)) {
        return MC_ERROR_NONE;
    }
    return error.code != MC_ERROR_NONE ? error.code : MC_ERROR_INTERNAL;
}

/* a generated PLAY packet gives its expected outcome */
static bool applies(McInventory *inventory, int32_t packet_id,
    const InvPacket *packet)
{
    return apply_hex(inventory, packet_id, packet->hex) == packet->result;
}

/* a generated CONFIGURATION packet gives its expected outcome */
static bool applies_config(McInventory *inventory, int32_t packet_id,
    const InvPacket *packet)
{
    return apply_config_hex(inventory, packet_id, packet->hex) == packet->result;
}

/* every query of a generated tag table has its expected answer */
static bool tags_hold(const McInventory *inventory, const InvTagQuery *queries,
    size_t count)
{
    bool ok = true;
    for (size_t i = 0U; i < count; i++) {
        ok = ok && mc777_inv_tag_contains(inventory, queries[i].registry,
            queries[i].tag, queries[i].id) == queries[i].contains;
    }
    return ok;
}

/* an ingredient holds exactly these item ids, in this order */
static bool ingredient_items_are(const Mc777Ingredient *ingredient,
    const int32_t *items, size_t count)
{
    bool ok = ingredient->count == count;
    for (size_t i = 0U; ok && i < count; i++) {
        ok = ingredient->items[i] == items[i];
    }
    return ok;
}

/* cost B of an offer: the expected stack, or empty when absent */
static bool cost_b_is(const McItemStack *cost_b, const InvOffer *expected)
{
    return expected->has_cost_b
        ? cost_b->item_id == expected->cost_b_item && cost_b->count == expected->cost_b_count
        : mc777_stack_is_empty(cost_b);
}

/* the numbers and flags of an offer */
static bool offer_fields_are(const Mc777MerchantOffer *offer, const InvOffer *expected)
{
    return offer->uses == expected->uses && offer->max_uses == expected->max_uses
        && offer->xp == expected->xp && offer->special_price_diff == expected->special_price_diff
        && offer->demand == expected->demand
        && float_bits(offer->price_multiplier) == expected->price_multiplier_bits
        && offer->out_of_stock == expected->out_of_stock;
}

/* McInventory through mc777_inv_init when MENUS-A builds menus, else by hand */
static McInventory *new_inventory(McLocalPlayer *player)
{
    McInventory *inventory = calloc(1U, sizeof(*inventory));
    if (inventory == NULL) exit(2);
    if (menus_ok) {
        McError error;
        memset(&error, 0, sizeof(error));
        if (!mc777_inv_init(inventory, player, &error)) {
            fprintf(stderr, "mc777_inv_init failed (%d)\n", (int)error.code);
            exit(2);
        }
        return inventory;
    }
    inventory->player = player;
    inventory->enabled_features = MC777_FEATURE_VANILLA;
    inventory->inventory_menu.container_id = MC777_CONTAINER_ID_INVENTORY;
    inventory->inventory_menu.menu_type = MC_MENU_INVENTORY;
    inventory->inventory_menu.slot_count = INV_INVENTORY_MENU_SLOTS;
    return inventory;
}

static void free_inventory(McInventory *inventory)
{
    if (!menus_ok) {
        /* the stub mc777_menu_free releases nothing */
        Mc777Menu *menus[2] = { &inventory->inventory_menu, &inventory->open_menu };
        for (size_t i = 0U; i < 2U; i++) {
            mc777_inv_offers_free(menus[i]->offers, menus[i]->offer_count);
            menus[i]->offers = NULL;
            menus[i]->offer_count = 0U;
            mc777_stack_clear(&menus[i]->carried);
        }
    }
    mc777_inv_free(inventory);
    free(inventory);
}

static void detect_slots(void)
{
    McReader reader;
    const unsigned char max_stack[1] = { 0x63 };
    mc_reader_init(&reader, max_stack, sizeof(max_stack));
    hash_ok = mc777_component_skip(MC777_DC_MAX_STACK_SIZE, &reader)
        && mc_reader_remaining(&reader) == 0U;
    itemdata_ok = mc777_item_key(ID_STONE) != NULL;
    McInventory *probe = calloc(1U, sizeof(*probe));
    Mc777Menu *menu = calloc(1U, sizeof(*menu));
    if (probe == NULL || menu == NULL) exit(2);
    menus_ok = mc777_menu_init_inventory(probe, menu, NULL);
    mc777_menu_free(menu);
    if (menus_ok) {
        McError error;
        memset(&error, 0, sizeof(error));
        if (mc777_inv_init(probe, NULL, &error)) {
            gm_ok = mc777_gm_client_side_close(probe, NULL);
        }
        mc777_inv_free(probe);
    }
    free(menu);
    free(probe);
}

/* ---- ItemStack ---- */

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [ItemStack] ---- */
/* ItemStack.OPTIONAL_STREAM_CODEC (ENC) and OPTIONAL_UNTRUSTED_STREAM_CODEC (_UNTRUSTED) as hex */
#define INV_EMPTY_MAX_STACK_SIZE 1 /* ItemStack.EMPTY.getMaxStackSize() */
#define INV_ENC_EMPTY "00" /* ItemStack.EMPTY */
#define INV_ENC_EMPTY_UNTRUSTED "00"
#define INV_ENC_STONE_X5 "05010000" /* new ItemStack(STONE, 5) */
#define INV_ENC_STONE_X5_UNTRUSTED "05010000"
#define INV_ENC_STONE_X127 "7f010000"
#define INV_ENC_STONE_X300 "ac02010000"
#define INV_PATCH_EMPTY "0000" /* DataComponentPatch.STREAM_CODEC of EMPTY */
/* ItemStack.isEmpty() */
#define INV_IS_EMPTY_AIR_X5 true
#define INV_IS_EMPTY_STONE_X0 true
#define INV_IS_EMPTY_STONE_X_MINUS_3 true
/* ItemStack.split(amount) of a stone stack: the count taken and the count left */
static const struct {
    int32_t count, amount, taken, left;
} INV_SPLITS[] = {
    { 64, 10, 10, 54 },
    { 5, 100, 5, 0 },
    { 5, 0, 0, 5 },
    { 5, -3, 0, 8 },
    { 1, 1, 1, 0 },
    { 0, 3, 0, 0 }
};
/* ItemStack.copyWithCount of stone x5 */
#define INV_COPY_WITH_COUNT_0_IS_EMPTY true
#define INV_COPY_WITH_COUNT_70_ITEM ID_STONE
#define INV_COPY_WITH_COUNT_70_COUNT 70
/* isSameItemSameComponents (SISC), matches, isSameItem; air x4 is item 0 with a count */
#define INV_SISC_STONE3_STONE5 true
#define INV_SISC_STONE3_DIRT3 false
#define INV_SISC_EMPTY_AIR4 true
#define INV_SISC_STONE3_EMPTY false
#define INV_MATCHES_STONE3_COPY true
#define INV_MATCHES_STONE3_STONE5 false
#define INV_SAME_ITEM_STONE3_STONE5 true
#define INV_SAME_ITEM_EMPTY_AIR4 true
#define INV_AIR4_MAX_STACK_SIZE 1
/* patched stacks: DataComponentPatch.STREAM_CODEC of the patch (PATCH), the stack encodings */
#define INV_PATCH_MAX_STACK_99 "01000163" /* set(MAX_STACK_SIZE, 99) */
#define INV_ENC_STONE_X70_MAX_STACK_99 "460101000163"
#define INV_ENC_STONE_X70_MAX_STACK_99_UNTRUSTED "46010100010163"
#define INV_MAX_STACK_STONE_X70_MAX_STACK_99 99
#define INV_PATCH_NAMED_X "01000608000178" /* set(CUSTOM_NAME, Component.literal("x")) */
#define INV_ENC_STONE_X3_NAMED_X "030101000608000178"
#define INV_ENC_STONE_X3_NAMED_X_UNTRUSTED "03010100060408000178"
#define INV_SISC_STONE3_NAMED false
#define INV_SISC_NAMED_COPY true
#define INV_MATCHES_NAMED_COPY true
/* damage 3, name "x", repair cost 5, !tool */
#define INV_PATCH_SWORD_MULTI "03010303060800017813051c"
#define INV_ENC_SWORD_MULTI "019a0803010303060800017813051c"
#define INV_ENC_SWORD_MULTI_UNTRUSTED "019a0803010301030604080001781301051c"
#define INV_PATCH_NO_MAX_DAMAGE "000102" /* remove(MAX_DAMAGE) */
#define INV_ENC_SWORD_NO_MAX_DAMAGE "019a08000102"
#define INV_ENC_SWORD_NO_MAX_DAMAGE_UNTRUSTED "019a08000102"
#define INV_PATCH_NO_MAX_STACK "000101" /* remove(MAX_STACK_SIZE) */
#define INV_MAX_STACK_STONE_NO_MAX_STACK 1
#define INV_MAX_STACK_ENDER_PEARL_X16 16
/* ---- END GENERATED expected ---- */

static void test_stack_basics(void)
{
    McItemStack stack, other;
    McError error;
    memset(&stack, 0, sizeof(stack));
    memset(&other, 0, sizeof(other));
    memset(&error, 0, sizeof(error));

    check(mc777_stack_is_empty(&stack), "zeroed stack is ItemStack.EMPTY");
    check(mc777_stack_max_size(&stack) == INV_EMPTY_MAX_STACK_SIZE, "EMPTY.getMaxStackSize()");
    check(strcmp(stack_hex(&stack, false), INV_ENC_EMPTY) == 0, "EMPTY encodes");
    check(strcmp(stack_hex(&stack, true), INV_ENC_EMPTY_UNTRUSTED) == 0, "EMPTY untrusted encodes");

    check(mc777_stack_set(&stack, ID_STONE, 5, NULL, 0U, &error), "stack_set stone x5");
    check(stack.components == NULL && stack.components_size == 0U, "stone x5 has no patch");
    check(strcmp(stack_hex(&stack, false), INV_ENC_STONE_X5) == 0, "stone x5 encodes");
    check(strcmp(stack_hex(&stack, true), INV_ENC_STONE_X5_UNTRUSTED) == 0,
        "stone x5 untrusted encodes");
    check(mc777_stack_set(&stack, ID_STONE, 127, NULL, 0U, &error)
        && strcmp(stack_hex(&stack, false), INV_ENC_STONE_X127) == 0, "stone x127 encodes");
    check(mc777_stack_set(&stack, ID_STONE, 300, NULL, 0U, &error)
        && strcmp(stack_hex(&stack, false), INV_ENC_STONE_X300) == 0, "stone x300 encodes");
    {
        unsigned char empty_patch[8];
        const size_t size = unhex(INV_PATCH_EMPTY, empty_patch, sizeof(empty_patch));
        check(mc777_stack_set(&stack, ID_STONE, 2, empty_patch, size, &error)
            && stack.components == NULL, "DataComponentPatch.EMPTY bytes store no patch");
    }
    check(mc777_stack_set(&stack, ID_AIR, 5, NULL, 0U, &error)
        && mc777_stack_is_empty(&stack) == INV_IS_EMPTY_AIR_X5, "air x5 is empty");
    check(mc777_stack_set(&stack, ID_STONE, 0, NULL, 0U, &error)
        && mc777_stack_is_empty(&stack) == INV_IS_EMPTY_STONE_X0, "stone x0 is empty");
    check(mc777_stack_set(&stack, ID_STONE, -3, NULL, 0U, &error)
        && mc777_stack_is_empty(&stack) == INV_IS_EMPTY_STONE_X_MINUS_3, "stone x-3 is empty");
    memset(&error, 0, sizeof(error));
    check(!mc777_stack_set(&stack, MC777_GEN_ITEM_COUNT, 1, NULL, 0U, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT, "stack_set rejects item 1658");
    memset(&error, 0, sizeof(error));
    check(!mc777_stack_set(&stack, ID_STONE, 1, NULL, 3U, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT, "stack_set rejects NULL patch with size");
    memset(&error, 0, sizeof(error));
    {
        const unsigned char trailing[3] = { 0x00, 0x00, 0x00 };
        check(!mc777_stack_set(&stack, ID_STONE, 1, trailing, 3U, &error)
            && error.code == MC_ERROR_INVALID_ARGUMENT, "stack_set rejects trailing patch bytes");
    }

    /* ItemStack.split */
    for (size_t i = 0U; i < COUNT_OF(INV_SPLITS); i++) {
        char name[96];
        snprintf(name, sizeof(name), "split(%d) of stone x%d -> %d, %d left",
            (int)INV_SPLITS[i].amount, (int)INV_SPLITS[i].count, (int)INV_SPLITS[i].taken,
            (int)INV_SPLITS[i].left);
        check(mc777_stack_set(&stack, ID_STONE, INV_SPLITS[i].count, NULL, 0U, &error)
            && mc777_stack_split(&stack, INV_SPLITS[i].amount, &other, &error)
            && mc777_inv_stack_count(&other) == INV_SPLITS[i].taken
            && mc777_inv_stack_count(&stack) == INV_SPLITS[i].left
            && (INV_SPLITS[i].taken == 0) == mc777_stack_is_empty(&other)
            && (INV_SPLITS[i].left == 0) == mc777_stack_is_empty(&stack), name);
    }

    /* ItemStack.copyWithCount */
    check(mc777_stack_set(&stack, ID_STONE, 5, NULL, 0U, &error)
        && mc777_stack_copy_with_count(&other, &stack, 0, &error)
        && mc777_stack_is_empty(&other) == INV_COPY_WITH_COUNT_0_IS_EMPTY, "copyWithCount(0)");
    check(mc777_stack_copy_with_count(&other, &stack, 70, &error)
        && other.count == INV_COPY_WITH_COUNT_70_COUNT
        && other.item_id == INV_COPY_WITH_COUNT_70_ITEM,
        "copyWithCount(70)");
    check(mc777_stack_copy(&stack, &stack, &error) && stack.count == 5,
        "copy onto itself keeps the stack");

    /* isSameItem / isSameItemSameComponents / matches on unpatched stacks */
    McItemStack stone3, stone5, dirt, empty, air;
    memset(&stone3, 0, sizeof(stone3));
    memset(&stone5, 0, sizeof(stone5));
    memset(&dirt, 0, sizeof(dirt));
    memset(&empty, 0, sizeof(empty));
    memset(&air, 0, sizeof(air));
    air.count = 4; /* item 0 with a count */
    check(mc777_stack_set(&stone3, ID_STONE, 3, NULL, 0U, &error)
        && mc777_stack_set(&stone5, ID_STONE, 5, NULL, 0U, &error)
        && mc777_stack_set(&dirt, ID_DIRT, 3, NULL, 0U, &error), "fixtures");
    check(mc777_stack_same_item_same_components(&stone3, &stone5) == INV_SISC_STONE3_STONE5,
        "sisc stone3 stone5");
    check(mc777_stack_same_item_same_components(&stone3, &dirt) == INV_SISC_STONE3_DIRT3,
        "sisc stone dirt");
    check(mc777_stack_same_item_same_components(&empty, &air) == INV_SISC_EMPTY_AIR4,
        "sisc empty air");
    check(mc777_stack_same_item_same_components(&stone3, &empty) == INV_SISC_STONE3_EMPTY,
        "sisc stone empty");
    check(mc777_stack_copy(&other, &stone3, &error)
        && mc777_stack_matches(&stone3, &other) == INV_MATCHES_STONE3_COPY, "matches stone3 copy");
    check(mc777_stack_matches(&stone3, &stone5) == INV_MATCHES_STONE3_STONE5,
        "matches stone3 stone5");
    check(mc777_stack_same_item(&stone3, &stone5) == INV_SAME_ITEM_STONE3_STONE5,
        "isSameItem stone3 stone5");
    check(mc777_stack_same_item(&empty, &air) == INV_SAME_ITEM_EMPTY_AIR4, "isSameItem empty air");
    check(mc777_stack_max_size(&air) == INV_AIR4_MAX_STACK_SIZE, "air stack max size");

    /* stored patches (written as stored: no decoding) */
    attach_patch(&stack, ID_STONE, 70, INV_PATCH_MAX_STACK_99);
    check(strcmp(stack_hex(&stack, false), INV_ENC_STONE_X70_MAX_STACK_99) == 0,
        "stone x70 max_stack 99 encodes");
    attach_patch(&other, ID_STONE, 3, INV_PATCH_NAMED_X);
    check(strcmp(stack_hex(&other, false), INV_ENC_STONE_X3_NAMED_X) == 0, "named stone encodes");
    check(mc777_stack_same_item_same_components(&stone3, &other) == INV_SISC_STONE3_NAMED,
        "sisc stone named");
    attach_patch(&stack, ID_DIAMOND_SWORD, 1, INV_PATCH_SWORD_MULTI);
    check(strcmp(stack_hex(&stack, false), INV_ENC_SWORD_MULTI) == 0,
        "sword damage 3, name x, repair 5, !tool encodes");
    attach_patch(&stack, ID_DIAMOND_SWORD, 1, INV_PATCH_NO_MAX_DAMAGE);
    check(strcmp(stack_hex(&stack, false), INV_ENC_SWORD_NO_MAX_DAMAGE) == 0,
        "sword !max_damage encodes");
    check(strcmp(stack_hex(&stack, true), INV_ENC_SWORD_NO_MAX_DAMAGE_UNTRUSTED) == 0,
        "sword !max_damage untrusted encodes");

    if (hash_ok) {
        attach_patch(&stack, ID_STONE, 70, INV_PATCH_MAX_STACK_99);
        check(strcmp(stack_hex(&stack, true), INV_ENC_STONE_X70_MAX_STACK_99_UNTRUSTED) == 0,
            "stone x70 max_stack 99 untrusted encodes");
        attach_patch(&stack, ID_STONE, 3, INV_PATCH_NAMED_X);
        check(strcmp(stack_hex(&stack, true), INV_ENC_STONE_X3_NAMED_X_UNTRUSTED) == 0,
            "named stone untrusted encodes");
        attach_patch(&stack, ID_DIAMOND_SWORD, 1, INV_PATCH_SWORD_MULTI);
        check(strcmp(stack_hex(&stack, true), INV_ENC_SWORD_MULTI_UNTRUSTED) == 0,
            "sword multi untrusted encodes");
        check(mc777_stack_copy(&dirt, &other, &error)
            && mc777_stack_same_item_same_components(&other, &dirt) == INV_SISC_NAMED_COPY
            && mc777_stack_matches(&other, &dirt) == INV_MATCHES_NAMED_COPY,
            "named named copy match");
    } else {
        skip("untrusted encoding of patched stacks and patch equality", "HASH");
    }
    if (hash_ok && itemdata_ok) {
        attach_patch(&stack, ID_STONE, 70, INV_PATCH_MAX_STACK_99);
        check(mc777_stack_max_size(&stack) == INV_MAX_STACK_STONE_X70_MAX_STACK_99,
            "max_stack 99 patch");
        attach_patch(&stack, ID_STONE, 1, INV_PATCH_NO_MAX_STACK);
        check(mc777_stack_max_size(&stack) == INV_MAX_STACK_STONE_NO_MAX_STACK,
            "removed max_stack");
        check(mc777_stack_set(&stack, ID_ENDER_PEARL, 16, NULL, 0U, &error)
            && mc777_stack_max_size(&stack) == INV_MAX_STACK_ENDER_PEARL_X16, "ender pearl max");
    } else {
        skip("getMaxStackSize through components", "HASH and ITEMDATA");
    }

    mc777_stack_clear(&stack);
    mc777_stack_clear(&other);
    mc777_stack_clear(&stone3);
    mc777_stack_clear(&stone5);
    mc777_stack_clear(&dirt);
}

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [ItemStack decode] ---- */
/* ItemStack.OPTIONAL_STREAM_CODEC.decode, then OPTIONAL_STREAM_CODEC.encode of the result; out
 * NULL: decode throws */
static const struct {
    const char *in, *out;
} INV_DECODE_PLAIN[] = {
    { "05010000", "05010000" }, /* stone x5 */
    { "00", "00" }, /* EMPTY */
    { "ffffffff0f", "00" }, /* count -1 */
    { "05000000", "00" }, /* air x5 */
    { "0501000103", "05010000" }, /* stone x5 removing DAMAGE, a type stone lacks */
    { "01fa0c0000", NULL }, /* item id past the item registry */
    { "010101007a00", NULL }, /* component type past the registry */
    { "019a08ffffffff070103", NULL } /* 2147483647 added + 1 removed wraps negative */
};
/* decodes that normalize removals against the prototype */
#define INV_DECODE_NEGPOS_IN "019a08ffffffff0f020313" /* -1 added + 2 removed */
#define INV_DECODE_NEGPOS_OUT "019a0800020313"
#define INV_DECODE_NO_MAX_STACK_IN "0101000101" /* stone x1, remove(MAX_STACK_SIZE) */
#define INV_DECODE_NO_MAX_STACK_OUT "0101000101"
/* decode, then OPTIONAL_STREAM_CODEC, OPTIONAL_UNTRUSTED_STREAM_CODEC and getMaxStackSize() of
 * the result */
static const struct {
    const char *in, *out, *untrusted;
    int32_t max;
} INV_DECODE_CASES[] = {
    { "019a0801000101", "019a080000", "019a080000", 1 }, /* MAX_STACK_SIZE 1, the prototype value */
    /* DAMAGE 10, DAMAGE 5, !DAMAGE */
    { "019a080201030a030503", "019a08000103", "019a08000103", 1 },
    /* DAMAGE 5, REPAIR_COST 2 */
    { "019a08020003051302", "019a08020003051302", "019a080200030105130102", 1 },
    /* 2 added, -1 removed */
    { "019a0802ffffffff0f03051302", "019a08020003051302", "019a080200030105130102", 1 },
    /* damage 3, name "x", repair cost 5, !tool */
    { "019a0803010303060800017813051c", "019a0803010303060800017813051c",
      "019a0803010301030604080001781301051c", 1 },
    /* REPAIR_COST 5, DAMAGE 3, DAMAGE 0, !TOOL, !DAMAGE */
    { "019a0803021305030303001c03", "019a0801021305031c", "019a080102130105031c", 1 },
    { "460101000163", "460101000163", "46010100010163", 99 }, /* stone x70, MAX_STACK_SIZE 99 */
    { "10f1090000", "10f1090000", "10f1090000", 16 }, /* ender pearl x16 */
    { "019a08000102", "019a08000102", "019a08000102", 1 } /* !MAX_DAMAGE */
};
/* isSameItemSameComponents of two decoded stacks */
static const struct {
    const char *a, *b, *name;
    bool sisc;
} INV_DECODE_SISC[] = {
    { "019a08020003051302", "019a0803010303060800017813051c", "sisc damage5+repair2 vs multi",
      false },
    { "019a080201030a030503", "019a08000103", "sisc of equal normalized patches", true },
    { "019a0801000101", "019a08000102", "sisc maxdefault vs !max_damage", false },
    { "05010000", "460101000163", "sisc plain vs max99", false }
};
/* ---- END GENERATED expected ---- */

static void test_stack_decode(void)
{
    McItemStack stack;
    McError error;
    size_t left = 0U;
    memset(&stack, 0, sizeof(stack));

    /* decode cases that need no component codec */
    for (size_t i = 0U; i < COUNT_OF(INV_DECODE_PLAIN); i++) {
        char name[96];
        memset(&error, 0, sizeof(error));
        const bool ok = read_hex(&stack, INV_DECODE_PLAIN[i].in, &error, &left);
        snprintf(name, sizeof(name), "decode %s", INV_DECODE_PLAIN[i].in);
        if (INV_DECODE_PLAIN[i].out == NULL) {
            check(!ok && error.code == MC_ERROR_INVALID_PACKET_BODY, name);
        } else {
            check(ok && left == 0U
                && strcmp(stack_hex(&stack, false), INV_DECODE_PLAIN[i].out) == 0, name);
        }
    }

    if (itemdata_ok) {
        memset(&error, 0, sizeof(error));
        check(read_hex(&stack, INV_DECODE_NEGPOS_IN, &error, &left) && left == 0U
            && strcmp(stack_hex(&stack, false), INV_DECODE_NEGPOS_OUT) == 0,
            "decode negative positive count keeps removals");
        check(read_hex(&stack, INV_DECODE_NO_MAX_STACK_IN, &error, &left)
            && strcmp(stack_hex(&stack, false), INV_DECODE_NO_MAX_STACK_OUT) == 0,
            "decode stone !max_stack keeps the removal");
    } else {
        skip("removal normalization against prototypes", "ITEMDATA");
    }

    if (hash_ok && itemdata_ok) {
        for (size_t i = 0U; i < COUNT_OF(INV_DECODE_CASES); i++) {
            char name[96];
            memset(&error, 0, sizeof(error));
            const bool ok = read_hex(&stack, INV_DECODE_CASES[i].in, &error, &left);
            snprintf(name, sizeof(name), "decode %s", INV_DECODE_CASES[i].in);
            check(ok && left == 0U, name);
            snprintf(name, sizeof(name), "re-encode %s", INV_DECODE_CASES[i].in);
            check(strcmp(stack_hex(&stack, false), INV_DECODE_CASES[i].out) == 0, name);
            snprintf(name, sizeof(name), "untrusted re-encode %s", INV_DECODE_CASES[i].in);
            check(strcmp(stack_hex(&stack, true), INV_DECODE_CASES[i].untrusted) == 0, name);
            snprintf(name, sizeof(name), "max stack size of %s", INV_DECODE_CASES[i].in);
            check(mc777_stack_max_size(&stack) == INV_DECODE_CASES[i].max, name);
        }
        McItemStack a, b;
        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        for (size_t i = 0U; i < COUNT_OF(INV_DECODE_SISC); i++) {
            check(read_hex(&a, INV_DECODE_SISC[i].a, &error, NULL)
                && read_hex(&b, INV_DECODE_SISC[i].b, &error, NULL)
                && mc777_stack_same_item_same_components(&a, &b) == INV_DECODE_SISC[i].sisc,
                INV_DECODE_SISC[i].name);
        }
        mc777_stack_clear(&a);
        mc777_stack_clear(&b);
        unsigned char patch[8];
        const size_t size = unhex(INV_PATCH_MAX_STACK_99, patch, sizeof(patch));
        check(mc777_stack_set(&stack, ID_STONE, 70, patch, size, &error)
            && strcmp(stack_hex(&stack, false), INV_ENC_STONE_X70_MAX_STACK_99) == 0,
            "stack_set decodes a patch");
    } else {
        skip("patch decode and normalization", "HASH and ITEMDATA");
    }
    mc777_stack_clear(&stack);
}

/* ---- Identifier ---- */

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [Identifier] ---- */
/* Identifier.parse(in).toString(); out NULL: parse throws */
static const struct {
    const char *in, *out;
} INV_IDENTIFIERS[] = {
    { "ender_pearl", "minecraft:ender_pearl" },
    { ":foo", "minecraft:foo" },
    { "Foo", NULL },
    { "a:b:c", NULL },
    { "..:x", NULL },
    { ".:x", ".:x" },
    { "minecraft:", "minecraft:" },
    { "my-ns.x_1:path/to.thing-2", "my-ns.x_1:path/to.thing-2" },
    { "ns:pa th", NULL },
    { "", "minecraft:" }
};
/* ---- END GENERATED expected ---- */

static void test_identifiers(void)
{
    for (size_t i = 0U; i < COUNT_OF(INV_IDENTIFIERS); i++) {
        Mc777InvId id;
        char name[96];
        snprintf(name, sizeof(name), "Identifier.parse(\"%s\")", INV_IDENTIFIERS[i].in);
        const bool ok = mc777_inv_id_from_cstr(INV_IDENTIFIERS[i].in, &id);
        if (INV_IDENTIFIERS[i].out == NULL) {
            check(!ok, name);
            continue;
        }
        char *text = ok ? mc777_inv_id_dup(&id, NULL) : NULL;
        check(text != NULL && strcmp(text, INV_IDENTIFIERS[i].out) == 0
            && mc777_inv_id_matches(INV_IDENTIFIERS[i].out, &id), name);
        free(text);
    }
}

/* ---- Inventory ---- */

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [Inventory] ---- */
/* Inventory.setItem / getItem; ACCEPTED: setItem does not throw */
#define INV_GET_ITEM_40_AFTER_SET_SHIELD ID_SHIELD
#define INV_SET_ITEM_43_ACCEPTED true
#define INV_SET_ITEM_MINUS_1_ACCEPTED false
/* Inventory.getSelectedSlot() after setSelectedSlot(n) (3, then 9 and -1, which throw) */
#define INV_SELECTED_AFTER_SET_3 3
#define INV_SELECTED_AFTER_SET_9 3
#define INV_SELECTED_AFTER_SET_MINUS_1 3
/* Inventory.removeFromSelected with stone x10 in the selected slot 3 */
#define INV_REMOVE_ONE_COUNT 1 /* removeFromSelected(false) */
#define INV_REMOVE_ONE_LEFT 9
#define INV_REMOVE_ALL_COUNT 9 /* removeFromSelected(true) */
#define INV_REMOVE_ALL_LEAVES_EMPTY true
#define INV_REMOVE_FROM_EMPTY_IS_EMPTY true /* again: the slot is empty */
/* ---- END GENERATED expected ---- */

static void test_inventory(void)
{
    McInventory *inventory = new_inventory(NULL);
    McItemStack stack, removed;
    McError error;
    memset(&stack, 0, sizeof(stack));
    memset(&removed, 0, sizeof(removed));
    memset(&error, 0, sizeof(error));

    check(mc777_stack_set(&stack, ID_SHIELD, 1, NULL, 0U, &error)
        && mc777_inv_set_item(inventory, MC777_INV_SLOT_OFFHAND, &stack, &error)
        && inventory->items[40].item_id == INV_GET_ITEM_40_AFTER_SET_SHIELD, "setItem(40, shield)");
    check(mc777_inv_item(inventory, 40) == &inventory->items[40], "getItem(40)");
    check(mc777_inv_item(inventory, 43) == NULL && mc777_inv_item(inventory, -1) == NULL,
        "getItem out of range");
    check(mc777_inv_set_item(inventory, 43, &stack, &error) == INV_SET_ITEM_43_ACCEPTED,
        "setItem(43) ignored");
    memset(&error, 0, sizeof(error));
    check(mc777_inv_set_item(inventory, -1, &stack, &error) == INV_SET_ITEM_MINUS_1_ACCEPTED
        && error.code == MC_ERROR_INVALID_ARGUMENT, "setItem(-1) throws");

    mc777_inv_set_selected(inventory, 3);
    check(inventory->selected == INV_SELECTED_AFTER_SET_3, "setSelectedSlot(3)");
    mc777_inv_set_selected(inventory, 9);
    check(inventory->selected == INV_SELECTED_AFTER_SET_9, "setSelectedSlot(9) rejected");
    mc777_inv_set_selected(inventory, -1);
    check(inventory->selected == INV_SELECTED_AFTER_SET_MINUS_1, "setSelectedSlot(-1) rejected");

    check(mc777_stack_set(&stack, ID_STONE, 10, NULL, 0U, &error)
        && mc777_inv_set_item(inventory, 3, &stack, &error), "slot 3 stone x10");
    check(mc777_inv_remove_from_selected(inventory, false, &removed, &error)
        && removed.count == INV_REMOVE_ONE_COUNT
        && inventory->items[3].count == INV_REMOVE_ONE_LEFT,
        "removeFromSelected(false)");
    check(mc777_inv_remove_from_selected(inventory, true, &removed, &error)
        && removed.count == INV_REMOVE_ALL_COUNT
        && mc777_stack_is_empty(&inventory->items[3]) == INV_REMOVE_ALL_LEAVES_EMPTY,
        "removeFromSelected(true)");
    check(mc777_inv_remove_from_selected(inventory, true, &removed, &error)
        && mc777_stack_is_empty(&removed) == INV_REMOVE_FROM_EMPTY_IS_EMPTY,
        "removeFromSelected of an empty slot");

    McMenuInfo info;
    memset(&info, 0xff, sizeof(info));
    mc777_inv_menu_info(inventory, &info);
    check(info.container_id == INV_INVENTORY_MENU_ID && info.menu_type == MC_MENU_INVENTORY,
        "containerMenu is the InventoryMenu");
    check(mc777_inv_carried(inventory) == &inventory->inventory_menu.carried,
        "carried of the InventoryMenu");
    int32_t value = 0;
    /* the first index past the InventoryMenu's data slots */
    check(!mc777_inv_data(inventory, INV_INVENTORY_MENU_DATA_SLOTS, &value),
        "InventoryMenu has no data");
    check(mc777_inv_menu_by_id(inventory, INV_INVENTORY_MENU_ID) == &inventory->inventory_menu
        && mc777_inv_menu_by_id(inventory, 3) == NULL, "menu_by_id");
    check(mc777_inv_slot(inventory, 3, 0) == NULL
        && mc777_inv_slot(inventory, INV_INVENTORY_MENU_ID, INV_INVENTORY_MENU_SLOTS) == NULL,
        "slot lookup out of range");

    mc777_stack_clear(&stack);
    mc777_stack_clear(&removed);
    free_inventory(inventory);
}

/* ---- ItemCooldowns ---- */

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [ItemCooldowns] ---- */
/* ItemCooldowns.getCooldownPercent(ender pearl, 0.0F) as float bits */
/* addCooldown(ender_pearl, 3), then the percent before each of five ticks */
static const uint32_t INV_COOLDOWN_3_PERCENT_BITS[] = {
    1065353216U, 1059760811U, 1051372203U, 0U, 0U
};
#define INV_COOLDOWN_3_ENTRIES_AFTER_TICKS 0U /* entries left */
#define INV_COOLDOWN_MINUS_2_PERCENT_BITS 1065353216U /* addCooldown(ender_pearl, -2) */
#define INV_COOLDOWN_MINUS_2_AFTER_TICK_PERCENT_BITS 0U /* one tick later */
/* one tick more, addCooldown 7, two ticks */
#define INV_COOLDOWN_7_AFTER_2_TICKS_PERCENT_BITS 1060559726U
#define INV_COOLDOWN_REMOVED_PERCENT_BITS 0U /* removeCooldown(ender_pearl) */
/* ClientboundCooldownPacket */
/* (ender_pearl, 3) */
static const InvPacket INV_PKT_COOLDOWN_PEARL_3 = {
    "156d696e6563726166743a656e6465725f706561726c03",
    MC_ERROR_NONE
};
#define INV_AFTER_COOLDOWN_PEARL_3_ENTRIES 1U
#define INV_AFTER_COOLDOWN_PEARL_3_PERCENT_BITS 1065353216U
/* (ender_pearl, 0) */
static const InvPacket INV_PKT_COOLDOWN_PEARL_0 = {
    "156d696e6563726166743a656e6465725f706561726c00",
    MC_ERROR_NONE
};
#define INV_AFTER_COOLDOWN_PEARL_0_ENTRIES 0U
/* group "Foo", duration 3 */
static const InvPacket INV_PKT_COOLDOWN_INVALID_ID = { "03466f6f03", MC_ERROR_INVALID_PACKET_BODY };
/* (ender_pearl, 3) and a byte more */
static const InvPacket INV_PKT_COOLDOWN_TRAILING = {
    "156d696e6563726166743a656e6465725f706561726c0300",
    MC_ERROR_TRAILING_BYTES
};
/* getCooldownGroup and isOnCooldown of item stacks */
#define INV_COOLDOWN_GROUP_ENDER_PEARL "minecraft:ender_pearl"
#define INV_ON_COOLDOWN_PEARL true /* after addCooldown(ender_pearl, 3) */
#define INV_ON_COOLDOWN_EMPTY_AFTER_AIR_GROUP true /* after addCooldown(minecraft:air, 5) */
/* UseCooldown(1.0F, test:group) */
#define INV_ENC_PEARL_USE_COOLDOWN_TEST_GROUP "01f10901001a3f800000010a746573743a67726f7570"
#define INV_COOLDOWN_GROUP_USE_COOLDOWN "test:group"
/* ---- END GENERATED expected ---- */

static void test_cooldowns(void)
{
    McInventory *inventory = new_inventory(NULL);
    Mc777InvId pearl, group;
    McError error;
    memset(&error, 0, sizeof(error));
    check(mc777_inv_id_from_cstr("ender_pearl", &pearl), "pearl id");

    /* addCooldown(ender_pearl, 3), then percent before each of five ticks */
    check(mc777_inv_add_cooldown(inventory, &pearl, 3, &error), "addCooldown 3");
    for (size_t i = 0U; i < COUNT_OF(INV_COOLDOWN_3_PERCENT_BITS); i++) {
        char name[64];
        snprintf(name, sizeof(name), "cooldown percent at tick %u", (unsigned int)i);
        check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl))
            == INV_COOLDOWN_3_PERCENT_BITS[i], name);
        mc777_inv_player_tick(inventory);
    }
    check(inventory->cooldown_count == INV_COOLDOWN_3_ENTRIES_AFTER_TICKS,
        "expired cooldown removed");
    /* a negative duration stays until the next tick */
    check(mc777_inv_add_cooldown(inventory, &pearl, -2, &error)
        && float_bits(mc777_inv_cooldown_percent(inventory, &pearl))
            == INV_COOLDOWN_MINUS_2_PERCENT_BITS, "negative duration is on cooldown");
    mc777_inv_player_tick(inventory);
    check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl))
        == INV_COOLDOWN_MINUS_2_AFTER_TICK_PERCENT_BITS, "negative duration ends after one tick");
    mc777_inv_player_tick(inventory);
    check(mc777_inv_add_cooldown(inventory, &pearl, 7, &error), "addCooldown 7");
    mc777_inv_player_tick(inventory);
    mc777_inv_player_tick(inventory);
    check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl))
        == INV_COOLDOWN_7_AFTER_2_TICKS_PERCENT_BITS, "cooldown 7 after two ticks");
    mc777_inv_remove_cooldown(inventory, &pearl);
    check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl))
        == INV_COOLDOWN_REMOVED_PERCENT_BITS, "removeCooldown");

    /* ClientboundCooldownPacket */
    check(applies(inventory, MC777_INV_CB_COOLDOWN, &INV_PKT_COOLDOWN_PEARL_3)
        && inventory->cooldown_count == INV_AFTER_COOLDOWN_PEARL_3_ENTRIES
        && float_bits(mc777_inv_cooldown_percent(inventory, &pearl))
            == INV_AFTER_COOLDOWN_PEARL_3_PERCENT_BITS, "cooldown packet adds");
    check(applies(inventory, MC777_INV_CB_COOLDOWN, &INV_PKT_COOLDOWN_PEARL_0)
        && inventory->cooldown_count == INV_AFTER_COOLDOWN_PEARL_0_ENTRIES,
        "cooldown packet with duration 0 removes");
    check(applies(inventory, MC777_INV_CB_COOLDOWN, &INV_PKT_COOLDOWN_INVALID_ID),
        "cooldown packet with an invalid identifier");
    check(applies(inventory, MC777_INV_CB_COOLDOWN, &INV_PKT_COOLDOWN_TRAILING),
        "cooldown packet with trailing bytes");

    if (itemdata_ok) {
        McItemStack stack, empty;
        memset(&stack, 0, sizeof(stack));
        memset(&empty, 0, sizeof(empty));
        check(mc777_stack_set(&stack, ID_ENDER_PEARL, 1, NULL, 0U, &error)
            && mc777_inv_cooldown_group(&stack, &group)
            && mc777_inv_id_matches(INV_COOLDOWN_GROUP_ENDER_PEARL, &group),
            "pearl cooldown group");
        check(mc777_inv_add_cooldown(inventory, &pearl, 3, &error)
            && mc777_inv_on_cooldown(inventory, &stack) == INV_ON_COOLDOWN_PEARL,
            "pearl on cooldown");
        check(mc777_inv_id_from_cstr("minecraft:air", &group)
            && mc777_inv_add_cooldown(inventory, &group, 5, &error)
            && mc777_inv_on_cooldown(inventory, &empty) == INV_ON_COOLDOWN_EMPTY_AFTER_AIR_GROUP,
            "air group covers empty stacks");
        mc777_stack_clear(&stack);
    } else {
        skip("cooldown groups of item stacks", "ITEMDATA");
    }
    if (hash_ok && itemdata_ok) {
        McItemStack stack;
        memset(&stack, 0, sizeof(stack));
        check(read_hex(&stack, INV_ENC_PEARL_USE_COOLDOWN_TEST_GROUP, &error, NULL)
            && mc777_inv_cooldown_group(&stack, &group)
            && mc777_inv_id_matches(INV_COOLDOWN_GROUP_USE_COOLDOWN, &group), "USE_COOLDOWN group");
        mc777_stack_clear(&stack);
    } else {
        skip("USE_COOLDOWN cooldown groups", "HASH and ITEMDATA");
    }
    free_inventory(inventory);
}

/* ---- clientbound PLAY packets ---- */

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [player packets] ---- */
/* ClientboundSetPlayerInventoryPacket */
/* (40, shield) */
static const InvPacket INV_PKT_SET_PLAYER_INVENTORY_40_SHIELD = { "2801a60b0000", MC_ERROR_NONE };
#define INV_AFTER_SET_PLAYER_INVENTORY_40_ITEM ID_SHIELD
#define INV_AFTER_SET_PLAYER_INVENTORY_40_COUNT 1
/* (43, stone x3) */
static const InvPacket INV_PKT_SET_PLAYER_INVENTORY_43 = { "2b03010000", MC_ERROR_NONE };
/* (-1, stone x3) */
static const InvPacket INV_PKT_SET_PLAYER_INVENTORY_MINUS_1 = {
    "ffffffff0f03010000",
    MC_ERROR_INVALID_PACKET_BODY
};
/* (40, EMPTY) and a byte more */
static const InvPacket INV_PKT_SET_PLAYER_INVENTORY_TRAILING = {
    "280000",
    MC_ERROR_TRAILING_BYTES
};
/* (40, shield) cut after the count */
static const InvPacket INV_PKT_SET_PLAYER_INVENTORY_TRUNCATED = {
    "2801",
    MC_ERROR_INVALID_PACKET_BODY
};
#define INV_AFTER_FAILED_PACKETS_40_ITEM ID_SHIELD /* slot 40 after the packets above */
/* (40, EMPTY) */
static const InvPacket INV_PKT_SET_PLAYER_INVENTORY_40_EMPTY = { "2800", MC_ERROR_NONE };
#define INV_AFTER_SET_PLAYER_INVENTORY_40_EMPTY_IS_EMPTY true
/* ClientboundSetHeldSlotPacket, then Inventory.getSelectedSlot() */
static const InvPacket INV_PKT_SET_HELD_SLOT_5 = { "05", MC_ERROR_NONE };
#define INV_AFTER_SET_HELD_SLOT_5 5
static const InvPacket INV_PKT_SET_HELD_SLOT_9 = { "09", MC_ERROR_NONE };
#define INV_AFTER_SET_HELD_SLOT_9 5
static const InvPacket INV_PKT_SET_HELD_SLOT_MINUS_1 = { "ffffffff0f", MC_ERROR_NONE };
#define INV_AFTER_SET_HELD_SLOT_MINUS_1 5
/* container packets while the InventoryMenu (container 0) is the open menu */
/* (7, state 3, slot 2, stone x2) */
static const InvPacket INV_PKT_SET_SLOT_7_2_CLOSED = { "0703000202010000", MC_ERROR_NONE };
/* (9, state 1, [stone], EMPTY) */
static const InvPacket INV_PKT_SET_CONTENT_9_CLOSED = { "0901010101000000", MC_ERROR_NONE };
/* (7, 1, -3) */
static const InvPacket INV_PKT_SET_DATA_7_1_CLOSED = { "070001fffd", MC_ERROR_NONE };
/* (0, 0, 5) */
static const InvPacket INV_PKT_SET_DATA_0_0 = { "0000000005", MC_ERROR_INVALID_PACKET_BODY };
/* (0, state 3, slot 46, stone x2) */
static const InvPacket INV_PKT_SET_SLOT_0_46 = { "0003002e02010000", MC_ERROR_INVALID_PACKET_BODY };
/* (0, state 3, slot -1, stone x2) */
static const InvPacket INV_PKT_SET_SLOT_0_MINUS_1 = {
    "0003ffff02010000",
    MC_ERROR_INVALID_PACKET_BODY
};
/* (0, state 9, 47 x EMPTY, EMPTY) */
static const InvPacket INV_PKT_SET_CONTENT_0_47_ITEMS = {
    "00092f0000000000000000000000000000000000000000000000000000000000"
    "00000000000000000000000000000000000000",
    MC_ERROR_INVALID_PACKET_BODY
};
/* (0, state 9) with item count -1 */
static const InvPacket INV_PKT_SET_CONTENT_NEGATIVE_COUNT = {
    "0009ffffffff0f00",
    MC_ERROR_INVALID_PACKET_BODY
};
/* (0, state 9), 5 items, the body ends */
static const InvPacket INV_PKT_SET_CONTENT_COUNT_PAST_BODY = {
    "000905",
    MC_ERROR_INVALID_PACKET_BODY
};
/* (7, menu type 25, "Dispenser") */
static const InvPacket INV_PKT_OPEN_SCREEN_TYPE_PAST_REGISTRY = {
    "071908000944697370656e736572",
    MC_ERROR_INVALID_PACKET_BODY
};
/* (7, generic_3x3, an END tag title) */
static const InvPacket INV_PKT_OPEN_SCREEN_END_TITLE = { "070600", MC_ERROR_INVALID_PACKET_BODY };
/* with the menu the test opens: container 7, generic_3x3, 45 slots, 3 data slots */
static const InvPacket INV_PKT_SET_DATA_7_1_OPEN = { "070001fffd", MC_ERROR_NONE }; /* (7, 1, -3) */
/* (7, 3, 1) */
static const InvPacket INV_PKT_SET_DATA_7_3_OPEN = { "0700030001", MC_ERROR_INVALID_PACKET_BODY };
static const InvPacket INV_PKT_SET_DATA_8_3_OPEN = { "080003fffd", MC_ERROR_NONE }; /* (8, 3, -3) */
/* (7, state 3, slot 99, stone x2) */
static const InvPacket INV_PKT_SET_SLOT_7_99_OPEN = {
    "0703006302010000",
    MC_ERROR_INVALID_PACKET_BODY
};
/* ---- END GENERATED expected ---- */

static void test_player_packets(void)
{
    McInventory *inventory = new_inventory(NULL);

    check(applies(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY,
              &INV_PKT_SET_PLAYER_INVENTORY_40_SHIELD)
        && inventory->items[40].item_id == INV_AFTER_SET_PLAYER_INVENTORY_40_ITEM
        && inventory->items[40].count == INV_AFTER_SET_PLAYER_INVENTORY_40_COUNT,
        "set_player_inventory 40 shield");
    check(applies(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY, &INV_PKT_SET_PLAYER_INVENTORY_43),
        "set_player_inventory 43");
    check(applies(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY,
              &INV_PKT_SET_PLAYER_INVENTORY_MINUS_1),
        "set_player_inventory -1");
    check(applies(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY,
              &INV_PKT_SET_PLAYER_INVENTORY_TRAILING),
        "set_player_inventory trailing byte");
    check(applies(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY,
              &INV_PKT_SET_PLAYER_INVENTORY_TRUNCATED),
        "set_player_inventory truncated");
    check(inventory->items[40].item_id == INV_AFTER_FAILED_PACKETS_40_ITEM,
        "failed packets keep slot 40");
    check(applies(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY,
              &INV_PKT_SET_PLAYER_INVENTORY_40_EMPTY)
        && mc777_stack_is_empty(&inventory->items[40])
            == INV_AFTER_SET_PLAYER_INVENTORY_40_EMPTY_IS_EMPTY,
        "set_player_inventory clears");

    check(applies(inventory, MC777_INV_CB_SET_HELD_SLOT, &INV_PKT_SET_HELD_SLOT_5)
        && inventory->selected == INV_AFTER_SET_HELD_SLOT_5, "set_held_slot 5");
    check(applies(inventory, MC777_INV_CB_SET_HELD_SLOT, &INV_PKT_SET_HELD_SLOT_9)
        && inventory->selected == INV_AFTER_SET_HELD_SLOT_9, "set_held_slot 9");
    check(applies(inventory, MC777_INV_CB_SET_HELD_SLOT, &INV_PKT_SET_HELD_SLOT_MINUS_1)
        && inventory->selected == INV_AFTER_SET_HELD_SLOT_MINUS_1, "set_held_slot -1");
    check(mc777_inv_apply_packet(inventory, MC777_INV_CB_SET_HELD_SLOT, NULL, 0U, NULL) == false,
        "set_held_slot without a body fails");
    check(apply_hex(inventory, 0x7f, "0102") == MC_ERROR_NONE, "unknown packet ignored");

    /* container packets while the InventoryMenu is the open menu */
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, &INV_PKT_SET_SLOT_7_2_CLOSED),
        "set_slot for a closed container");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, &INV_PKT_SET_CONTENT_9_CLOSED),
        "set_content for a closed container");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_DATA, &INV_PKT_SET_DATA_7_1_CLOSED),
        "set_data for a closed container");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_DATA, &INV_PKT_SET_DATA_0_0),
        "set_data on the InventoryMenu");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, &INV_PKT_SET_SLOT_0_46),
        "set_slot 46 of the InventoryMenu");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, &INV_PKT_SET_SLOT_0_MINUS_1),
        "set_slot -1 of the InventoryMenu");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, &INV_PKT_SET_CONTENT_0_47_ITEMS),
        "set_content of 47 items for 46 slots");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT,
              &INV_PKT_SET_CONTENT_NEGATIVE_COUNT),
        "set_content negative count");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT,
              &INV_PKT_SET_CONTENT_COUNT_PAST_BODY),
        "set_content count past the body");
    check(applies(inventory, MC777_INV_CB_OPEN_SCREEN, &INV_PKT_OPEN_SCREEN_TYPE_PAST_REGISTRY),
        "open_screen menu type past the registry");
    check(applies(inventory, MC777_INV_CB_OPEN_SCREEN, &INV_PKT_OPEN_SCREEN_END_TITLE),
        "open_screen END title");

    /* an open menu with three data slots (container 7) */
    inventory->menu_open = true;
    inventory->open_menu.container_id = 7;
    inventory->open_menu.menu_type = MC_MENU_GENERIC_3X3;
    inventory->open_menu.slot_count = 45;
    inventory->open_menu.data_count = 3;
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_DATA, &INV_PKT_SET_DATA_7_1_OPEN),
        "set_data index 1 of container 7");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_DATA, &INV_PKT_SET_DATA_7_3_OPEN),
        "set_data index 3 of container 7");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_DATA, &INV_PKT_SET_DATA_8_3_OPEN),
        "set_data for another container");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, &INV_PKT_SET_SLOT_7_99_OPEN),
        "set_slot 99 of container 7");
    McMenuInfo info;
    mc777_inv_menu_info(inventory, &info);
    check(info.container_id == 7 && info.menu_type == MC_MENU_GENERIC_3X3 && info.slot_count == 45
        && info.data_count == 3, "menu_info of the open menu");
    check(mc777_inv_carried(inventory) == &inventory->open_menu.carried, "carried of the open menu");
    inventory->menu_open = false;
    memset(&inventory->open_menu, 0, sizeof(inventory->open_menu));

    free_inventory(inventory);
}

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [merchant offers] ---- */
/* ClientboundMerchantOffersPacket(5, [emerald x3 + dirt x2 -> bread x6, emerald x1 -> stone out
 * of stock], level 3, xp 70, progress, no restock) */
#define INV_MERCHANT_OFFERS_BODY \
    "0502f507030006ab0800000137020000000000020000000c0000000500000000" \
    "3d4ccccd00000000f5070100010100000001000000040000000400000001ffff" \
    "fffe3e4ccccd0000000003460100"
/* APPLIED: MerchantMenu.getOffers() holds the offers after the packet */
/* the InventoryMenu is open */
static const InvPacket INV_PKT_MERCHANT_OFFERS_NO_MENU = {
    INV_MERCHANT_OFFERS_BODY,
    MC_ERROR_NONE
};
#define INV_MERCHANT_OFFERS_APPLIED_NO_MENU false
/* container 5 is a generic_3x3 */
static const InvPacket INV_PKT_MERCHANT_OFFERS_GENERIC_3X3 = {
    INV_MERCHANT_OFFERS_BODY,
    MC_ERROR_NONE
};
#define INV_MERCHANT_OFFERS_APPLIED_GENERIC_3X3 false
/* container 5 is a merchant */
static const InvPacket INV_PKT_MERCHANT_OFFERS_MERCHANT = {
    INV_MERCHANT_OFFERS_BODY,
    MC_ERROR_NONE
};
/* MerchantMenu.getOffers() after it (price multiplier as float bits) */
static const InvOffer INV_MERCHANT_OFFERS[] = {
    { ID_EMERALD, 3, true, ID_DIRT, 2, "06ab080000", 2, 12, 5, 0, 0, 1028443341U, false },
    { ID_EMERALD, 1, false, 0, 0, "01010000", 4, 4, 1, -2, 0, 1045220557U, true }
};
/* MerchantMenu.getTraderLevel, getTraderXp, showProgressBar, canRestock */
#define INV_MERCHANT_LEVEL 3
#define INV_MERCHANT_XP 70
#define INV_MERCHANT_SHOW_PROGRESS true
#define INV_MERCHANT_CAN_RESTOCK false
/* one offer, uses 1 of 4, demand 7, sent with the out-of-stock flag set */
static const InvPacket INV_PKT_MERCHANT_EXHAUSTED = {
    "0501f5070100010100000001000000010000000400000001fffffffe3e4ccccd"
    "0000000703460100",
    MC_ERROR_NONE
};
#define INV_EXHAUSTED_OFFER_COUNT 1U
#define INV_EXHAUSTED_OFFER_USES 4
#define INV_EXHAUSTED_OFFER_MAX_USES 4
#define INV_EXHAUSTED_OFFER_DEMAND 7
#define INV_EXHAUSTED_OFFER_OUT_OF_STOCK true
/* an offer with an EMPTY result, then no cost B and the numbers above */
static const InvPacket INV_PKT_MERCHANT_EMPTY_RESULT = {
    "0501f50701000000000000010000000400000001fffffffe3e4ccccd00000007"
    "03460100",
    MC_ERROR_INVALID_PACKET_BODY
};
#define INV_AFTER_EMPTY_RESULT_OFFER_COUNT 1U
/* offer count -1 */
static const InvPacket INV_PKT_MERCHANT_NEGATIVE_COUNT = {
    "05ffffffff0f03460100",
    MC_ERROR_INVALID_PACKET_BODY
};
/* ---- END GENERATED expected ---- */

static void test_merchant_offers(void)
{
    McInventory *inventory = new_inventory(NULL);

    /* while no merchant menu is open */
    check(applies(inventory, MC777_INV_CB_MERCHANT_OFFERS, &INV_PKT_MERCHANT_OFFERS_NO_MENU)
        && (inventory->open_menu.offers != NULL) == INV_MERCHANT_OFFERS_APPLIED_NO_MENU,
        "merchant_offers without a merchant menu");
    inventory->menu_open = true;
    inventory->open_menu.container_id = 5;
    inventory->open_menu.menu_type = MC_MENU_GENERIC_3X3;
    check(applies(inventory, MC777_INV_CB_MERCHANT_OFFERS, &INV_PKT_MERCHANT_OFFERS_GENERIC_3X3)
        && (inventory->open_menu.offers != NULL) == INV_MERCHANT_OFFERS_APPLIED_GENERIC_3X3,
        "merchant_offers for a non merchant menu");
    inventory->open_menu.menu_type = MC_MENU_MERCHANT;
    check(applies(inventory, MC777_INV_CB_MERCHANT_OFFERS, &INV_PKT_MERCHANT_OFFERS_MERCHANT),
        "merchant_offers applied");
    const Mc777Menu *menu = &inventory->open_menu;
    check(menu->offer_count == COUNT_OF(INV_MERCHANT_OFFERS), "two offers");
    if (menu->offer_count == 2U) {
        const Mc777MerchantOffer *a = &menu->offers[0], *b = &menu->offers[1];
        const InvOffer *ea = &INV_MERCHANT_OFFERS[0], *eb = &INV_MERCHANT_OFFERS[1];
        check(a->cost_a.item_id == ea->cost_a_item && a->cost_a.count == ea->cost_a_count
            && a->cost_a.components == NULL, "offer 0 cost A");
        check(cost_b_is(&a->cost_b, ea), "offer 0 cost B");
        check(strcmp(stack_hex(&a->result, false), ea->result) == 0, "offer 0 result");
        check(offer_fields_are(a, ea), "offer 0 fields");
        check(b->cost_a.item_id == eb->cost_a_item && b->cost_a.count == eb->cost_a_count
            && cost_b_is(&b->cost_b, eb), "offer 1 costs");
        check(strcmp(stack_hex(&b->result, false), eb->result) == 0, "offer 1 result");
        check(offer_fields_are(b, eb), "offer 1 fields");
    }
    check(menu->merchant_level == INV_MERCHANT_LEVEL && menu->merchant_xp == INV_MERCHANT_XP
        && menu->merchant_show_progress == INV_MERCHANT_SHOW_PROGRESS
        && menu->merchant_can_restock == INV_MERCHANT_CAN_RESTOCK, "merchant level, xp and flags");

    /* setToOutOfStock: uses becomes maxUses */
    check(applies(inventory, MC777_INV_CB_MERCHANT_OFFERS, &INV_PKT_MERCHANT_EXHAUSTED)
        && menu->offer_count == INV_EXHAUSTED_OFFER_COUNT
        && menu->offers[0].uses == INV_EXHAUSTED_OFFER_USES
        && menu->offers[0].max_uses == INV_EXHAUSTED_OFFER_MAX_USES
        && menu->offers[0].demand == INV_EXHAUSTED_OFFER_DEMAND
        && menu->offers[0].out_of_stock == INV_EXHAUSTED_OFFER_OUT_OF_STOCK,
        "exhausted offer uses become max uses");
    check(applies(inventory, MC777_INV_CB_MERCHANT_OFFERS, &INV_PKT_MERCHANT_EMPTY_RESULT)
        && menu->offer_count == INV_AFTER_EMPTY_RESULT_OFFER_COUNT, "empty result");
    check(applies(inventory, MC777_INV_CB_MERCHANT_OFFERS, &INV_PKT_MERCHANT_NEGATIVE_COUNT),
        "negative offer count");
    free_inventory(inventory);
}

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [tags and recipes] ---- */
/* ClientboundUpdateRecipesPacket: furnace_input {oak_log, stone}, brewing_reagent {dirt};
 * stonecutter inputs [stone, granite] -> stone_slab and #minecraft:planks -> a composite of
 * every display kind */
#define INV_UPDATE_RECIPES_BODY \
    "02176d696e6563726166743a6675726e6163655f696e70757402a30101196d69" \
    "6e6563726166743a62726577696e675f72656167656e7401370203010204e302" \
    "00106d696e6563726166743a706c616e6b730a0600010904010600106d696e65" \
    "63726166743a706c616e6b73053703000003020003070000"
/* no item tag synced yet */
static const InvPacket INV_PKT_UPDATE_RECIPES_BEFORE_TAGS = {
    INV_UPDATE_RECIPES_BODY,
    MC_ERROR_INVALID_PACKET_BODY
};
/* ClientboundUpdateTagsPacket: item #minecraft:planks [oak_planks, 5000], #test:stones [stone,
 * granite]; block #minecraft:logs [46] */
static const InvPacket INV_PKT_UPDATE_TAGS = {
    "020e6d696e6563726166743a6974656d02106d696e6563726166743a706c616e"
    "6b73023f88270b746573743a73746f6e65730201020f6d696e6563726166743a"
    "626c6f636b010e6d696e6563726166743a6c6f6773012e",
    MC_ERROR_NONE
};
/* Holder.is(TagKey) after it (registry and tag go through Identifier.parse) */
static const InvTagQuery INV_TAGS_AFTER_UPDATE[] = {
    { "minecraft:item", "minecraft:planks", ID_OAK_PLANKS, true },
    { "minecraft:item", "minecraft:planks", 64, false },
    { "minecraft:item", "test:stones", ID_GRANITE, true },
    { "item", "planks", ID_OAK_PLANKS, true },
    { "minecraft:block", "minecraft:logs", 46, true }
};
/* after the tags */
static const InvPacket INV_PKT_UPDATE_RECIPES = { INV_UPDATE_RECIPES_BODY, MC_ERROR_NONE };
/* the ClientRecipeContainer of it: property sets present and RecipePropertySet.test */
#define INV_FURNACE_INPUT_PRESENT true
#define INV_FURNACE_INPUT_HAS_OAK_LOG true
#define INV_FURNACE_INPUT_HAS_STONE true
#define INV_FURNACE_INPUT_HAS_DIRT false
#define INV_BREWING_REAGENT_HAS_DIRT true
#define INV_SMOKER_INPUT_PRESENT false
/* its stonecutter inputs: count, a tag or the items, Ingredient.test */
#define INV_STONECUTTER_COUNT 2U
#define INV_STONECUTTER0_IS_TAG false
static const int32_t INV_STONECUTTER0_ITEMS[] = { ID_STONE, ID_GRANITE };
#define INV_STONECUTTER1_TAG "minecraft:planks"
#define INV_STONE_MATCHES_STONECUTTER0 true
#define INV_STONE_MATCHES_STONECUTTER1 false
#define INV_OAK_PLANKS_MATCHES_STONECUTTER1 true
#define INV_EMPTY_MATCHES_STONECUTTER1 false
/* malformed update_recipes bodies: no property set, one stonecutter entry */
/* an ingredient of no item */
static const InvPacket INV_PKT_RECIPES_EMPTY_INGREDIENT = {
    "00010100",
    MC_ERROR_INVALID_PACKET_BODY
};
#define INV_AFTER_REJECTED_RECIPES_STONECUTTER_COUNT 2U
/* an ingredient [air] */
static const InvPacket INV_PKT_RECIPES_AIR_INGREDIENT = {
    "0001020000",
    MC_ERROR_INVALID_PACKET_BODY
};
/* [stone], an item display without its item */
static const InvPacket INV_PKT_RECIPES_TRUNCATED_DISPLAY = {
    "0001020104",
    MC_ERROR_INVALID_PACKET_BODY
};
/* [stone], display type 11 */
static const InvPacket INV_PKT_RECIPES_DISPLAY_TYPE_PAST_REGISTRY = {
    "000102010b",
    MC_ERROR_INVALID_PACKET_BODY
};
/* [stone], smithing_trim display naming trim pattern 0 */
static const InvPacket INV_PKT_RECIPES_TRIM_PATTERN = {
    "0001020108000001",
    MC_ERROR_INVALID_PACKET_BODY
};
/* no property set, no stonecutter entry */
static const InvPacket INV_PKT_RECIPES_EMPTY = { "0000", MC_ERROR_NONE };
#define INV_AFTER_EMPTY_RECIPES_STONECUTTER_COUNT 0U
#define INV_AFTER_EMPTY_RECIPES_FURNACE_INPUT_PRESENT false
/* PLAY update_tags: item #minecraft:logs [oak_log] only */
static const InvPacket INV_PKT_UPDATE_TAGS_ITEM_LOGS = {
    "010e6d696e6563726166743a6974656d010e6d696e6563726166743a6c6f6773"
    "01a301",
    MC_ERROR_NONE
};
static const InvTagQuery INV_TAGS_AFTER_ITEM_LOGS[] = {
    { "minecraft:item", "minecraft:planks", ID_OAK_PLANKS, false },
    { "minecraft:item", "minecraft:logs", ID_OAK_LOG, true },
    { "minecraft:block", "minecraft:logs", 46, true }
};
/* the item registry with one tag, cut there */
static const InvPacket INV_PKT_UPDATE_TAGS_TRUNCATED = {
    "010e6d696e6563726166743a6974656d01",
    MC_ERROR_INVALID_PACKET_BODY
};
static const InvTagQuery INV_TAGS_AFTER_TRUNCATED[] = {
    { "minecraft:item", "minecraft:logs", ID_OAK_LOG, true }
};
/* ---- END GENERATED expected ---- */

static void test_arrow_tag(void)
{
    McInventory *inventory = new_inventory(NULL);
    McItemStack arrow = {.item_id = MC777_ITEM_ID_ARROW, .count = 1};
    McItemStack spectral = {.item_id = MC777_ITEM_ID_SPECTRAL_ARROW, .count = 1};
    McItemStack tipped = {.item_id = MC777_ITEM_ID_TIPPED_ARROW, .count = 1};
    McItemStack stone = {.item_id = ID_STONE, .count = 1};
    check(mc777_gm_is_arrow(inventory, &arrow) && mc777_gm_is_arrow(inventory, &tipped)
        && mc777_gm_is_arrow(inventory, &spectral) && !mc777_gm_is_arrow(inventory, &stone),
        "bow accepts vanilla arrows when the server omits the tag");

    unsigned char data[100];
    McPacket packet;
    McError error = {0};
    mc_packet_init(&packet, data, sizeof(data));
    mc_packet_varint(&packet, 1);
    mc_packet_string(&packet, "minecraft:item");
    mc_packet_varint(&packet, 1);
    mc_packet_string(&packet, "minecraft:arrows");
    size_t count_offset = packet.length;
    mc_packet_varint(&packet, 0);
    check(mc777_inv_apply_packet(inventory, MC777_INV_CB_UPDATE_TAGS, data, packet.length, &error)
        && !mc777_gm_is_arrow(inventory, &arrow), "bow respects an explicitly empty arrows tag");
    data[count_offset] = 1;
    mc_packet_varint(&packet, ID_STONE);
    check(mc777_inv_apply_packet(inventory, MC777_INV_CB_UPDATE_TAGS, data, packet.length, &error)
        && mc777_gm_is_arrow(inventory, &stone) && !mc777_gm_is_arrow(inventory, &spectral),
        "bow respects replacement contents of the arrows tag");
    free_inventory(inventory);
}

static void test_tags_and_recipes(void)
{
    McInventory *inventory = new_inventory(NULL);

    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES, &INV_PKT_UPDATE_RECIPES_BEFORE_TAGS),
        "update_recipes naming an item tag not synced yet");

    check(applies(inventory, MC777_INV_CB_UPDATE_TAGS, &INV_PKT_UPDATE_TAGS), "update_tags");
    check(tags_hold(inventory, INV_TAGS_AFTER_UPDATE, COUNT_OF(INV_TAGS_AFTER_UPDATE)),
        "tag membership");

    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES, &INV_PKT_UPDATE_RECIPES),
        "update_recipes");
    check(inventory->recipe_sets[MC777_RECIPE_SET_FURNACE_INPUT].present
            == INV_FURNACE_INPUT_PRESENT
        && mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_FURNACE_INPUT, ID_OAK_LOG)
            == INV_FURNACE_INPUT_HAS_OAK_LOG
        && mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_FURNACE_INPUT, ID_STONE)
            == INV_FURNACE_INPUT_HAS_STONE
        && mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_FURNACE_INPUT, ID_DIRT)
            == INV_FURNACE_INPUT_HAS_DIRT, "furnace_input set");
    check(mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_BREWING_REAGENT, ID_DIRT)
            == INV_BREWING_REAGENT_HAS_DIRT
        && inventory->recipe_sets[MC777_RECIPE_SET_SMOKER_INPUT].present
            == INV_SMOKER_INPUT_PRESENT,
        "brewing_reagent set");
    check(inventory->stonecutter_count == INV_STONECUTTER_COUNT, "two stonecutter inputs");
    if (inventory->stonecutter_count == 2U) {
        McItemStack stack, empty;
        McError error;
        memset(&stack, 0, sizeof(stack));
        memset(&empty, 0, sizeof(empty));
        memset(&error, 0, sizeof(error));
        check((inventory->stonecutter[0].tag != NULL) == INV_STONECUTTER0_IS_TAG
            && ingredient_items_are(&inventory->stonecutter[0], INV_STONECUTTER0_ITEMS,
                COUNT_OF(INV_STONECUTTER0_ITEMS)), "stonecutter 0 items");
        check(inventory->stonecutter[1].tag != NULL
            && strcmp(inventory->stonecutter[1].tag, INV_STONECUTTER1_TAG) == 0,
            "stonecutter 1 tag");
        check(mc777_stack_set(&stack, ID_STONE, 1, NULL, 0U, &error)
            && mc777_inv_ingredient_test(inventory, &inventory->stonecutter[0], &stack)
                == INV_STONE_MATCHES_STONECUTTER0
            && mc777_inv_ingredient_test(inventory, &inventory->stonecutter[1], &stack)
                == INV_STONE_MATCHES_STONECUTTER1, "stone against the stonecutter inputs");
        check(mc777_stack_set(&stack, ID_OAK_PLANKS, 1, NULL, 0U, &error)
            && mc777_inv_ingredient_test(inventory, &inventory->stonecutter[1], &stack)
                == INV_OAK_PLANKS_MATCHES_STONECUTTER1
            && mc777_inv_ingredient_test(inventory, &inventory->stonecutter[1], &empty)
                == INV_EMPTY_MATCHES_STONECUTTER1, "planks and EMPTY against the tag ingredient");
        mc777_stack_clear(&stack);
    }
    /* malformed update_recipes bodies */
    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES, &INV_PKT_RECIPES_EMPTY_INGREDIENT)
        && inventory->stonecutter_count == INV_AFTER_REJECTED_RECIPES_STONECUTTER_COUNT,
        "empty ingredient");
    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES, &INV_PKT_RECIPES_AIR_INGREDIENT),
        "air ingredient");
    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES, &INV_PKT_RECIPES_TRUNCATED_DISPLAY),
        "truncated slot display");
    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES,
              &INV_PKT_RECIPES_DISPLAY_TYPE_PAST_REGISTRY),
        "slot display type past the registry");
    /* smithing_trim with a pattern reference while no trim pattern was synced */
    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES, &INV_PKT_RECIPES_TRIM_PATTERN),
        "trim pattern reference without a registry");
    check(applies(inventory, MC777_INV_CB_UPDATE_RECIPES, &INV_PKT_RECIPES_EMPTY)
        && inventory->stonecutter_count == INV_AFTER_EMPTY_RECIPES_STONECUTTER_COUNT
        && inventory->recipe_sets[MC777_RECIPE_SET_FURNACE_INPUT].present
            == INV_AFTER_EMPTY_RECIPES_FURNACE_INPUT_PRESENT, "empty update_recipes");

    /* the PLAY update_tags replaces the tags of the registries it names */
    check(applies(inventory, MC777_INV_CB_UPDATE_TAGS, &INV_PKT_UPDATE_TAGS_ITEM_LOGS)
        && tags_hold(inventory, INV_TAGS_AFTER_ITEM_LOGS, COUNT_OF(INV_TAGS_AFTER_ITEM_LOGS)),
        "update_tags replaces per registry");
    check(applies(inventory, MC777_INV_CB_UPDATE_TAGS, &INV_PKT_UPDATE_TAGS_TRUNCATED)
        && tags_hold(inventory, INV_TAGS_AFTER_TRUNCATED, COUNT_OF(INV_TAGS_AFTER_TRUNCATED)),
        "truncated update_tags changes nothing");
    free_inventory(inventory);
}

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [configuration] ---- */
/* the enabled features as MC777_FEATURE_* bits: FeatureFlags.DEFAULT_FLAGS, then
 * FeatureFlags.REGISTRY.fromNames of each ClientboundUpdateEnabledFeaturesPacket */
#define INV_FEATURES_DEFAULT MC777_FEATURE_VANILLA
/* vanilla, trade_rebalance, test:unknown */
static const InvPacket INV_PKT_ENABLED_FEATURES = {
    "03116d696e6563726166743a76616e696c6c61196d696e6563726166743a7472"
    "6164655f726562616c616e63650c746573743a756e6b6e6f776e",
    MC_ERROR_NONE
};
#define INV_FEATURES_AFTER_UPDATE (MC777_FEATURE_VANILLA | MC777_FEATURE_TRADE_REBALANCE)
static const InvPacket INV_PKT_ENABLED_FEATURES_NONE = { "00", MC_ERROR_NONE };
#define INV_FEATURES_AFTER_NONE 0U
#define INV_AIR_ENABLED_WITHOUT_FEATURES true /* ItemStack.isItemEnabled */
/* ClientboundRegistryDataPacket(enchantment, [sharpness, riptide, test:custom {}]); the keys
 * RegistryDataCollector holds after it, in order, and their number after the packet twice */
#define INV_REGISTRY_DATA_BODY \
    "156d696e6563726166743a656e6368616e746d656e7403136d696e6563726166" \
    "743a73686172706e65737300116d696e6563726166743a72697074696465000b" \
    "746573743a637573746f6d010a00"
static const InvPacket INV_PKT_REGISTRY_DATA = { INV_REGISTRY_DATA_BODY, MC_ERROR_NONE };
static const char *const INV_REGISTRY_DATA_KEYS[] = {
    "minecraft:sharpness", "minecraft:riptide", "test:custom"
};
#define INV_REGISTRY_DATA_KEY_COUNT 3
/* the same packet again */
static const InvPacket INV_PKT_REGISTRY_DATA_AGAIN = { INV_REGISTRY_DATA_BODY, MC_ERROR_NONE };
#define INV_REGISTRY_DATA_SIZE_AFTER_TWO 6U
/* sharpness with data: an END tag */
static const InvPacket INV_PKT_REGISTRY_DATA_END_TAG = {
    "156d696e6563726166743a656e6368616e746d656e7401136d696e6563726166"
    "743a73686172706e6573730100",
    MC_ERROR_INVALID_PACKET_BODY
};
/* configuration update_tags: item #minecraft:planks [oak_planks], bound as RegistryDataCollector
 * binds the collected tags when the configuration ends */
static const InvPacket INV_PKT_CONFIG_UPDATE_TAGS = {
    "010e6d696e6563726166743a6974656d01106d696e6563726166743a706c616e"
    "6b73013f",
    MC_ERROR_NONE
};
static const InvTagQuery INV_TAGS_AFTER_CONFIG_UPDATE[] = {
    { "minecraft:item", "minecraft:planks", ID_OAK_PLANKS, true }
};
/* riptide spin attack strength (Enchantment.modifyTridentSpinAttackStrength of each enchantment
 * of the trident) as float bits; the patch is DataComponentPatch.STREAM_CODEC with the
 * enchantment ids received */
static const struct {
    const char *patch;
    uint32_t bits;
} INV_SPINS[] = {
    { "01000d010103", 1077936128U }, /* riptide 3 */
    { "01000d010101", 1069547520U }, /* riptide 1 */
    { "01000d010102", 1074790400U }, /* riptide 2 */
    { "01000d0101ff01", 1128267776U }, /* riptide 255 */
    { "01000d010003", 0U } /* sharpness 3 */
};
/* a new configuration phase: a new RegistryDataCollector; the tags stay bound */
#define INV_AFTER_CONFIGURATION_START_REGISTRY_SIZE 0U
static const InvTagQuery INV_TAGS_AFTER_CONFIGURATION_START[] = {
    { "minecraft:item", "minecraft:planks", ID_OAK_PLANKS, true }
};
/* ---- END GENERATED expected ---- */

static void test_configuration(void)
{
    McInventory *inventory = new_inventory(NULL);

    check(inventory->enabled_features == INV_FEATURES_DEFAULT, "FeatureFlags.DEFAULT_FLAGS");
    check(applies_config(inventory, MC777_INV_CFG_UPDATE_ENABLED_FEATURES,
              &INV_PKT_ENABLED_FEATURES)
        && inventory->enabled_features == INV_FEATURES_AFTER_UPDATE, "update_enabled_features");
    check(applies_config(inventory, MC777_INV_CFG_UPDATE_ENABLED_FEATURES,
              &INV_PKT_ENABLED_FEATURES_NONE)
        && inventory->enabled_features == INV_FEATURES_AFTER_NONE, "empty update_enabled_features");
    check(mc777_inv_item_enabled(inventory, ID_AIR) == INV_AIR_ENABLED_WITHOUT_FEATURES,
        "air is always enabled");
    inventory->enabled_features = MC777_FEATURE_VANILLA;

    check(applies_config(inventory, MC777_INV_CFG_REGISTRY_DATA, &INV_PKT_REGISTRY_DATA),
        "registry_data");
    const char *key0 = mc777_inv_registry_key(inventory, "minecraft:enchantment", 0);
    const char *key1 = mc777_inv_registry_key(inventory, "minecraft:enchantment", 1);
    const char *key2 = mc777_inv_registry_key(inventory, "enchantment", 2);
    check(key0 != NULL && strcmp(key0, INV_REGISTRY_DATA_KEYS[0]) == 0
        && key1 != NULL && strcmp(key1, INV_REGISTRY_DATA_KEYS[1]) == 0
        && key2 != NULL && strcmp(key2, INV_REGISTRY_DATA_KEYS[2]) == 0
        && mc777_inv_registry_key(inventory, "minecraft:enchantment", INV_REGISTRY_DATA_KEY_COUNT)
            == NULL, "registry_data keys in order");
    check(applies_config(inventory, MC777_INV_CFG_REGISTRY_DATA, &INV_PKT_REGISTRY_DATA_AGAIN)
        && mc777_inv_registry_size(inventory, "minecraft:enchantment")
            == INV_REGISTRY_DATA_SIZE_AFTER_TWO, "registry_data appends");
    check(applies_config(inventory, MC777_INV_CFG_REGISTRY_DATA, &INV_PKT_REGISTRY_DATA_END_TAG),
        "registry_data with an END tag");
    check(applies_config(inventory, MC777_INV_CFG_UPDATE_TAGS, &INV_PKT_CONFIG_UPDATE_TAGS)
        && tags_hold(inventory, INV_TAGS_AFTER_CONFIG_UPDATE,
            COUNT_OF(INV_TAGS_AFTER_CONFIG_UPDATE)),
        "configuration update_tags");
    check(apply_config_hex(inventory, 0x7f, "") == MC_ERROR_NONE, "unknown configuration packet");

    if (hash_ok) {
        McItemStack trident;
        memset(&trident, 0, sizeof(trident));
        for (size_t i = 0U; i < COUNT_OF(INV_SPINS); i++) {
            char name[64];
            snprintf(name, sizeof(name), "spin attack strength of %s", INV_SPINS[i].patch);
            attach_patch(&trident, ID_TRIDENT, 1, INV_SPINS[i].patch);
            check(float_bits(mc777_inv_spin_attack_strength(inventory, &trident))
                == INV_SPINS[i].bits, name);
        }
        mc777_stack_clear(&trident);
    } else {
        skip("riptide spin attack strength", "HASH");
    }

    mc777_inv_configuration_start(inventory);
    check(mc777_inv_registry_size(inventory, "minecraft:enchantment")
            == INV_AFTER_CONFIGURATION_START_REGISTRY_SIZE
        && tags_hold(inventory, INV_TAGS_AFTER_CONFIGURATION_START,
            COUNT_OF(INV_TAGS_AFTER_CONFIGURATION_START)),
        "configuration start clears the synced keys");
    free_inventory(inventory);
}

/* ---- packet sink ---- */

typedef struct {
    int calls;
    int32_t packet_id;
    size_t size;
} SinkLog;

static void sink(void *userdata, int32_t packet_id, const unsigned char *payload,
    size_t size)
{
    SinkLog *entry = userdata;
    (void)payload;
    entry->calls++;
    entry->packet_id = packet_id;
    entry->size = size;
}

static void test_send(void)
{
    McInventory *inventory = new_inventory(NULL);
    SinkLog session, action;
    unsigned char storage[8];
    McPacket packet;
    memset(&session, 0, sizeof(session));
    memset(&action, 0, sizeof(action));
    mc_packet_init(&packet, storage, sizeof(storage));
    mc_packet_varint(&packet, 300);

    mc777_inv_send(inventory, 12, &packet);
    check(!inventory->out_failed, "a packet without a sink is dropped");
    mc777_inv_set_default_out(inventory, sink, &session);
    mc777_inv_send(inventory, 12, &packet);
    check(session.calls == 1 && session.packet_id == 12 && session.size == 2U, "default sink");
    inventory->out = sink;
    inventory->out_userdata = &action;
    mc777_inv_send(inventory, 13, &packet);
    check(action.calls == 1 && action.packet_id == 13 && session.calls == 1, "action sink first");
    mc777_inv_send(inventory, 13, NULL);
    check(inventory->out_failed && action.calls == 1, "NULL packet marks out_failed");
    inventory->out_failed = false;
    packet.failed = true;
    mc777_inv_send(inventory, 13, &packet);
    check(inventory->out_failed && action.calls == 1, "failed packet marks out_failed");
    free_inventory(inventory);
}

/* ---- equipment view ---- */

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [equipment] ---- */
/* inputs: one item in each of these Inventory slots, hotbar slot 2 selected */
static const struct {
    int32_t slot, item;
} INV_EQUIPMENT_FILL[] = {
    { 2, ID_DIAMOND_SWORD },
    { MC777_INV_SLOT_FEET, ID_NETHERITE_BOOTS },
    { MC777_INV_SLOT_CHEST, ID_ELYTRA },
    { MC777_INV_SLOT_HEAD, ID_CARVED_PUMPKIN },
    { MC777_INV_SLOT_OFFHAND, ID_SHIELD },
    { MC777_INV_SLOT_BODY, ID_WOLF_ARMOR },
    { MC777_INV_SLOT_SADDLE, ID_SADDLE }
};
#define INV_EQUIPMENT_SELECTED 2
/* the stack of each EquipmentSlot (the selected one for MAINHAND): item, count, getDamageValue,
 * getMaxDamage, EQUIPPABLE slot (-1: none), GLIDER, UNBREAKABLE, USE_EFFECTS speedMultiplier
 * (UseEffects.DEFAULT when absent) and the spin attack strength, both as float bits */
static const struct {
    int slot;
    int32_t item, count, damage, max_damage;
    int8_t equippable;
    bool glider, unbreakable;
    uint32_t use_speed_multiplier_bits, spin_attack_strength_bits;
} INV_EQUIPMENT[] = {
    { MC777_SLOT_MAINHAND, ID_DIAMOND_SWORD, 1, 0, 1561, -1, false, false, 1045220557U, 0U },
    { MC777_SLOT_OFFHAND, ID_SHIELD, 1, 0, 336, MC777_SLOT_OFFHAND, false, false, 1045220557U, 0U },
    { MC777_SLOT_FEET, ID_NETHERITE_BOOTS, 1, 0, 481, MC777_SLOT_FEET, false, false, 1045220557U,
      0U },
    { MC777_SLOT_LEGS, ID_AIR, 0, 0, 0, -1, false, false, 1045220557U, 0U },
    { MC777_SLOT_CHEST, ID_ELYTRA, 1, 0, 432, MC777_SLOT_CHEST, true, false, 1045220557U, 0U },
    { MC777_SLOT_HEAD, ID_CARVED_PUMPKIN, 1, 0, 0, MC777_SLOT_HEAD, false, false, 1045220557U, 0U },
    { MC777_SLOT_BODY, ID_WOLF_ARMOR, 1, 0, 64, MC777_SLOT_BODY, false, false, 1045220557U, 0U },
    { MC777_SLOT_SADDLE, ID_SADDLE, 1, 0, 0, MC777_SLOT_SADDLE, false, false, 1045220557U, 0U }
};
/* the main hand with hotbar slot 0 selected */
#define INV_EQUIPMENT_EMPTY_MAINHAND_ITEM ID_AIR
#define INV_EQUIPMENT_EMPTY_MAINHAND_EQUIPPABLE -1
/* patched equipment: elytra with damage 431 and !glider, carved pumpkin made unbreakable */
#define INV_PATCH_ELYTRA_DAMAGE_431_NO_GLIDER "010103af0322"
#define INV_PATCHED_ELYTRA_DAMAGE 431
#define INV_PATCHED_ELYTRA_GLIDER false
#define INV_PATCH_UNBREAKABLE "010004"
#define INV_PATCHED_PUMPKIN_UNBREAKABLE true
/* ---- END GENERATED expected ---- */

static void test_equipment(void)
{
    McLocalPlayer *player = calloc(1U, sizeof(*player));
    if (player == NULL) exit(2);
    McInventory *inventory = new_inventory(player);
    McError error;
    memset(&error, 0, sizeof(error));
    for (size_t i = 0U; i < COUNT_OF(INV_EQUIPMENT_FILL); i++) {
        check(mc777_stack_set(&inventory->items[INV_EQUIPMENT_FILL[i].slot],
            INV_EQUIPMENT_FILL[i].item, 1, NULL, 0U, &error), "equipment fixture");
    }
    inventory->selected = INV_EQUIPMENT_SELECTED;
    mc777_inv_sync_equipment(inventory);
    const Mc777ItemStack *equipment = player->living.equipment;
    for (size_t i = 0U; i < COUNT_OF(INV_EQUIPMENT); i++) {
        const Mc777ItemStack *view = &equipment[INV_EQUIPMENT[i].slot];
        char name[64];
        snprintf(name, sizeof(name), "equipment slot %d", INV_EQUIPMENT[i].slot);
        check(view->item_id == INV_EQUIPMENT[i].item && view->count == INV_EQUIPMENT[i].count
            && view->max_damage == INV_EQUIPMENT[i].max_damage
            && view->damage == INV_EQUIPMENT[i].damage
            && view->equippable_slot == INV_EQUIPMENT[i].equippable
            && view->glider == INV_EQUIPMENT[i].glider
            && view->unbreakable == INV_EQUIPMENT[i].unbreakable
            && float_bits(view->use_speed_multiplier) == INV_EQUIPMENT[i].use_speed_multiplier_bits
            && float_bits(view->spin_attack_strength) == INV_EQUIPMENT[i].spin_attack_strength_bits,
            name);
    }
    inventory->selected = 0;
    mc777_inv_sync_equipment(inventory);
    check(equipment[MC777_SLOT_MAINHAND].item_id == INV_EQUIPMENT_EMPTY_MAINHAND_ITEM
        && equipment[MC777_SLOT_MAINHAND].equippable_slot
            == INV_EQUIPMENT_EMPTY_MAINHAND_EQUIPPABLE,
        "empty main hand");

    if (hash_ok) {
        attach_patch(&inventory->items[MC777_INV_SLOT_CHEST], ID_ELYTRA, 1,
            INV_PATCH_ELYTRA_DAMAGE_431_NO_GLIDER);
        attach_patch(&inventory->items[MC777_INV_SLOT_HEAD], ID_CARVED_PUMPKIN, 1,
            INV_PATCH_UNBREAKABLE);
        mc777_inv_sync_equipment(inventory);
        check(equipment[MC777_SLOT_CHEST].damage == INV_PATCHED_ELYTRA_DAMAGE
            && equipment[MC777_SLOT_CHEST].glider == INV_PATCHED_ELYTRA_GLIDER, "patched elytra");
        check(equipment[MC777_SLOT_HEAD].unbreakable == INV_PATCHED_PUMPKIN_UNBREAKABLE,
            "patched unbreakable");
    } else {
        skip("patched equipment components", "HASH");
    }
    free_inventory(inventory);
    free(player);
}

/* ---- paths through MENUS-A and GAMEMODE ---- */

/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [menu paths] ---- */
/* ClientboundContainerSetContentPacket(0, state 9, sword in menu slot 36, shield in 45, carried
 * dirt) */
static const InvPacket INV_PKT_SET_CONTENT_INVENTORY = {
    "00092e0000000000000000000000000000000000000000000000000000000000"
    "00000000000000019a080000000000000000000001a60b000001370000",
    MC_ERROR_NONE
};
/* Inventory.getItem(0) and getItem(40), the InventoryMenu's carried item after it */
#define INV_AFTER_SET_CONTENT_HOTBAR0_ITEM ID_DIAMOND_SWORD
#define INV_AFTER_SET_CONTENT_OFFHAND_ITEM ID_SHIELD
#define INV_AFTER_SET_CONTENT_CARRIED_ITEM ID_DIRT
/* (0, state 3, slot 36, stone x2) */
static const InvPacket INV_PKT_SET_SLOT_0_36 = { "0003002402010000", MC_ERROR_NONE };
#define INV_AFTER_SET_SLOT_HOTBAR0_ITEM ID_STONE
#define INV_AFTER_SET_SLOT_HOTBAR0_COUNT 2
static const InvPacket INV_PKT_SET_CURSOR_ITEM = { "07370000", MC_ERROR_NONE }; /* dirt x7 */
#define INV_AFTER_SET_CURSOR_CARRIED_COUNT 7
/* (7, generic_3x3, "Dispenser") */
static const InvPacket INV_PKT_OPEN_SCREEN_DISPENSER = {
    "070608000944697370656e736572",
    MC_ERROR_NONE
};
/* the open menu after it: open (not the InventoryMenu), containerId, menu type (MC_MENU_<key>) */
#define INV_AFTER_OPEN_SCREEN_MENU_OPEN true
#define INV_AFTER_OPEN_SCREEN_CONTAINER_ID 7
#define INV_AFTER_OPEN_SCREEN_MENU_TYPE MC_MENU_GENERIC_3X3
/* (7, state 3, slot 2, stone x2) */
static const InvPacket INV_PKT_SET_SLOT_7_2_OPEN = { "0703000202010000", MC_ERROR_NONE };
static const InvPacket INV_PKT_CONTAINER_CLOSE_7 = { "07", MC_ERROR_NONE };
#define INV_AFTER_CONTAINER_CLOSE_MENU_OPEN false
/* ---- END GENERATED expected ---- */

static void test_menu_paths(void)
{
    if (!menus_ok) {
        skip("container_set_content/set_slot/set_cursor/open_screen/mount/login/respawn", "MENUS-A");
        return;
    }
    McInventory *inventory = new_inventory(NULL);
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, &INV_PKT_SET_CONTENT_INVENTORY),
        "set_content of the InventoryMenu");
    check(inventory->items[0].item_id == INV_AFTER_SET_CONTENT_HOTBAR0_ITEM
        && inventory->items[MC777_INV_SLOT_OFFHAND].item_id == INV_AFTER_SET_CONTENT_OFFHAND_ITEM,
        "menu slot 36 is hotbar 0 and slot 45 the offhand");
    check(mc777_inv_carried(inventory)->item_id == INV_AFTER_SET_CONTENT_CARRIED_ITEM,
        "set_content carried");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, &INV_PKT_SET_SLOT_0_36)
        && inventory->items[0].item_id == INV_AFTER_SET_SLOT_HOTBAR0_ITEM
        && inventory->items[0].count == INV_AFTER_SET_SLOT_HOTBAR0_COUNT,
        "set_slot 36 of the InventoryMenu");
    check(applies(inventory, MC777_INV_CB_SET_CURSOR_ITEM, &INV_PKT_SET_CURSOR_ITEM)
        && mc777_inv_carried(inventory)->count == INV_AFTER_SET_CURSOR_CARRIED_COUNT,
        "set_cursor_item");
    check(applies(inventory, MC777_INV_CB_OPEN_SCREEN, &INV_PKT_OPEN_SCREEN_DISPENSER)
        && inventory->menu_open == INV_AFTER_OPEN_SCREEN_MENU_OPEN
        && inventory->open_menu.container_id == INV_AFTER_OPEN_SCREEN_CONTAINER_ID
        && inventory->open_menu.menu_type == INV_AFTER_OPEN_SCREEN_MENU_TYPE,
        "open_screen generic_3x3");
    check(applies(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, &INV_PKT_SET_SLOT_7_2_OPEN),
        "set_slot of the dispenser");
    if (gm_ok) {
        check(applies(inventory, MC777_INV_CB_CONTAINER_CLOSE, &INV_PKT_CONTAINER_CLOSE_7)
            && inventory->menu_open == INV_AFTER_CONTAINER_CLOSE_MENU_OPEN, "container_close");
    } else {
        skip("container_close", "GAMEMODE");
    }
    free_inventory(inventory);
}

int main(void)
{
    detect_slots();
    test_stack_basics();
    test_stack_decode();
    test_identifiers();
    test_inventory();
    test_cooldowns();
    test_player_packets();
    test_merchant_offers();
    test_arrow_tag();
    test_tags_and_recipes();
    test_configuration();
    test_send();
    test_equipment();
    test_menu_paths();
    if (failures != 0) {
        fprintf(stderr, "FAIL medium inventory (%d of %d checks)\n", failures, checks);
        return 1;
    }
    printf("PASS medium inventory (%d checks, %d groups skipped: HASH %s, ITEMDATA %s, "
           "MENUS-A %s, GAMEMODE %s)\n", checks, skipped, hash_ok ? "yes" : "stub",
        itemdata_ok ? "yes" : "stub", menus_ok ? "yes" : "stub", gm_ok ? "yes" : "stub");
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
