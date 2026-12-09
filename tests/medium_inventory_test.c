/* MEDIUM inventory tests (INVENTORY slot: ItemStack, Inventory, McInventory,
 * clientbound packets).
 *
 * Every expected value below was computed by running the 26.3 Mojang code
 * (ItemStack.OPTIONAL_STREAM_CODEC, ItemStack.split / copyWithCount /
 * isSameItemSameComponents / matches, Inventory, ItemCooldowns,
 * Identifier.parse, AddValue(LevelBasedValue.perLevel(1.5F, 0.75F)) and the
 * STREAM_CODEC of each clientbound packet) against the vanilla registries.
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

/* 26.3 item registry ids */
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
    inventory->inventory_menu.slot_count = 46;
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

static void test_stack_basics(void)
{
    McItemStack stack, other;
    McError error;
    memset(&stack, 0, sizeof(stack));
    memset(&other, 0, sizeof(other));
    memset(&error, 0, sizeof(error));

    check(mc777_stack_is_empty(&stack), "zeroed stack is ItemStack.EMPTY");
    check(mc777_stack_max_size(&stack) == 1, "EMPTY.getMaxStackSize() == 1");
    check(strcmp(stack_hex(&stack, false), "00") == 0, "EMPTY encodes 00");
    check(strcmp(stack_hex(&stack, true), "00") == 0, "EMPTY untrusted encodes 00");

    check(mc777_stack_set(&stack, ID_STONE, 5, NULL, 0U, &error), "stack_set stone x5");
    check(stack.components == NULL && stack.components_size == 0U, "stone x5 has no patch");
    check(strcmp(stack_hex(&stack, false), "05010000") == 0, "stone x5 encodes 05010000");
    check(strcmp(stack_hex(&stack, true), "05010000") == 0, "stone x5 untrusted encodes 05010000");
    check(mc777_stack_set(&stack, ID_STONE, 127, NULL, 0U, &error)
        && strcmp(stack_hex(&stack, false), "7f010000") == 0, "stone x127 encodes 7f010000");
    check(mc777_stack_set(&stack, ID_STONE, 300, NULL, 0U, &error)
        && strcmp(stack_hex(&stack, false), "ac02010000") == 0, "stone x300 encodes ac02010000");
    {
        const unsigned char empty_patch[2] = { 0x00, 0x00 };
        check(mc777_stack_set(&stack, ID_STONE, 2, empty_patch, 2U, &error)
            && stack.components == NULL, "DataComponentPatch.EMPTY bytes store no patch");
    }
    check(mc777_stack_set(&stack, ID_AIR, 5, NULL, 0U, &error)
        && mc777_stack_is_empty(&stack), "air x5 is empty");
    check(mc777_stack_set(&stack, ID_STONE, 0, NULL, 0U, &error)
        && mc777_stack_is_empty(&stack), "stone x0 is empty");
    check(mc777_stack_set(&stack, ID_STONE, -3, NULL, 0U, &error)
        && mc777_stack_is_empty(&stack), "stone x-3 is empty");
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
    static const struct {
        int32_t count, amount, taken, left;
    } splits[] = {
        { 64, 10, 10, 54 }, { 5, 100, 5, 0 }, { 5, 0, 0, 5 },
        { 5, -3, 0, 8 }, { 1, 1, 1, 0 }, { 0, 3, 0, 0 }
    };
    for (size_t i = 0U; i < sizeof(splits) / sizeof(splits[0]); i++) {
        char name[96];
        snprintf(name, sizeof(name), "split(%d) of stone x%d -> %d, %d left",
            (int)splits[i].amount, (int)splits[i].count, (int)splits[i].taken,
            (int)splits[i].left);
        check(mc777_stack_set(&stack, ID_STONE, splits[i].count, NULL, 0U, &error)
            && mc777_stack_split(&stack, splits[i].amount, &other, &error)
            && mc777_inv_stack_count(&other) == splits[i].taken
            && mc777_inv_stack_count(&stack) == splits[i].left
            && (splits[i].taken == 0) == mc777_stack_is_empty(&other)
            && (splits[i].left == 0) == mc777_stack_is_empty(&stack), name);
    }

    /* ItemStack.copyWithCount */
    check(mc777_stack_set(&stack, ID_STONE, 5, NULL, 0U, &error)
        && mc777_stack_copy_with_count(&other, &stack, 0, &error)
        && mc777_stack_is_empty(&other), "copyWithCount(0) is empty");
    check(mc777_stack_copy_with_count(&other, &stack, 70, &error)
        && other.count == 70 && other.item_id == ID_STONE, "copyWithCount(70) keeps 70");
    check(mc777_stack_copy(&stack, &stack, &error) && stack.count == 5,
        "copy onto itself keeps the stack");

    /* isSameItem / isSameItemSameComponents / matches on unpatched stacks */
    McItemStack stone3, stone5, dirt, empty, air;
    memset(&stone3, 0, sizeof(stone3));
    memset(&stone5, 0, sizeof(stone5));
    memset(&dirt, 0, sizeof(dirt));
    memset(&empty, 0, sizeof(empty));
    memset(&air, 0, sizeof(air));
    air.count = 4; /* item 0 with a count: still empty */
    check(mc777_stack_set(&stone3, ID_STONE, 3, NULL, 0U, &error)
        && mc777_stack_set(&stone5, ID_STONE, 5, NULL, 0U, &error)
        && mc777_stack_set(&dirt, ID_DIRT, 3, NULL, 0U, &error), "fixtures");
    check(mc777_stack_same_item_same_components(&stone3, &stone5), "sisc stone3 stone5 true");
    check(!mc777_stack_same_item_same_components(&stone3, &dirt), "sisc stone dirt false");
    check(mc777_stack_same_item_same_components(&empty, &air), "sisc empty empty true");
    check(!mc777_stack_same_item_same_components(&stone3, &empty), "sisc stone empty false");
    check(mc777_stack_copy(&other, &stone3, &error) && mc777_stack_matches(&stone3, &other),
        "matches stone3 copy true");
    check(!mc777_stack_matches(&stone3, &stone5), "matches stone3 stone5 false");
    check(mc777_stack_same_item(&stone3, &stone5), "isSameItem stone3 stone5 true");
    check(mc777_stack_same_item(&empty, &air), "isSameItem empty air true");
    check(mc777_stack_max_size(&air) == 1, "air stack max size 1");

    /* stored patches (written as stored: no decoding) */
    attach_patch(&stack, ID_STONE, 70, "01000163");
    check(strcmp(stack_hex(&stack, false), "460101000163") == 0, "stone x70 max_stack 99 encodes");
    attach_patch(&other, ID_STONE, 3, "0100060800" "0178");
    check(strcmp(stack_hex(&other, false), "030101000608000178") == 0, "named stone encodes");
    check(!mc777_stack_same_item_same_components(&stone3, &other), "sisc stone named false");
    attach_patch(&stack, ID_DIAMOND_SWORD, 1, "030103030608000178" "13051c");
    check(strcmp(stack_hex(&stack, false), "019a0803010303060800017813051c") == 0,
        "sword damage 3, name x, repair 5, !tool encodes");
    attach_patch(&stack, ID_DIAMOND_SWORD, 1, "000102");
    check(strcmp(stack_hex(&stack, false), "019a08000102") == 0, "sword !max_damage encodes");
    check(strcmp(stack_hex(&stack, true), "019a08000102") == 0, "sword !max_damage untrusted encodes");

    if (hash_ok) {
        attach_patch(&stack, ID_STONE, 70, "01000163");
        check(strcmp(stack_hex(&stack, true), "46010100010163") == 0,
            "stone x70 max_stack 99 untrusted encodes");
        attach_patch(&stack, ID_STONE, 3, "0100060800" "0178");
        check(strcmp(stack_hex(&stack, true), "03010100060408000178") == 0,
            "named stone untrusted encodes");
        attach_patch(&stack, ID_DIAMOND_SWORD, 1, "030103030608000178" "13051c");
        check(strcmp(stack_hex(&stack, true), "019a0803010301030604080001781301051c") == 0,
            "sword multi untrusted encodes");
        check(mc777_stack_copy(&dirt, &other, &error)
            && mc777_stack_same_item_same_components(&other, &dirt)
            && mc777_stack_matches(&other, &dirt), "named named copy match");
    } else {
        skip("untrusted encoding of patched stacks and patch equality", "HASH");
    }
    if (hash_ok && itemdata_ok) {
        attach_patch(&stack, ID_STONE, 70, "01000163");
        check(mc777_stack_max_size(&stack) == 99, "max_stack 99 patch gives 99");
        attach_patch(&stack, ID_STONE, 1, "000101");
        check(mc777_stack_max_size(&stack) == 1, "removed max_stack gives 1");
        check(mc777_stack_set(&stack, ID_ENDER_PEARL, 16, NULL, 0U, &error)
            && mc777_stack_max_size(&stack) == 16, "ender pearl max 16");
    } else {
        skip("getMaxStackSize through components", "HASH and ITEMDATA");
    }

    mc777_stack_clear(&stack);
    mc777_stack_clear(&other);
    mc777_stack_clear(&stone3);
    mc777_stack_clear(&stone5);
    mc777_stack_clear(&dirt);
}

static void test_stack_decode(void)
{
    McItemStack stack;
    McError error;
    size_t left = 0U;
    memset(&stack, 0, sizeof(stack));

    /* decode cases that need no component codec */
    static const struct {
        const char *in;
        const char *out; /* NULL: decode fails with INVALID_PACKET_BODY */
    } plain[] = {
        { "05010000", "05010000" },
        { "00", "00" },
        { "ffffffff0f", "00" },          /* negative count: EMPTY */
        { "05000000", "00" },            /* air: EMPTY */
        { "0501000103", "05010000" },    /* removal of a type stone lacks */
        { "01fa0c0000", NULL },          /* item 1658 out of the registry */
        { "010101007a00", NULL },        /* component type 122 */
        { "019a08ffffffff070103", NULL } /* positive + negative wraps negative */
    };
    for (size_t i = 0U; i < sizeof(plain) / sizeof(plain[0]); i++) {
        char name[96];
        memset(&error, 0, sizeof(error));
        const bool ok = read_hex(&stack, plain[i].in, &error, &left);
        snprintf(name, sizeof(name), "decode %s", plain[i].in);
        if (plain[i].out == NULL) {
            check(!ok && error.code == MC_ERROR_INVALID_PACKET_BODY, name);
        } else {
            check(ok && left == 0U && strcmp(stack_hex(&stack, false), plain[i].out) == 0, name);
        }
    }

    if (itemdata_ok) {
        memset(&error, 0, sizeof(error));
        check(read_hex(&stack, "019a08ffffffff0f020313", &error, &left) && left == 0U
            && strcmp(stack_hex(&stack, false), "019a0800020313") == 0,
            "decode negative positive count keeps removals");
        check(read_hex(&stack, "0101000101", &error, &left)
            && strcmp(stack_hex(&stack, false), "0101000101") == 0,
            "decode stone !max_stack keeps the removal");
    } else {
        skip("removal normalization against prototypes", "ITEMDATA");
    }

    if (hash_ok && itemdata_ok) {
        static const struct {
            const char *in, *out, *untrusted;
            int32_t max;
        } cases[] = {
            { "019a0801000101", "019a080000", "019a080000", 1 },
            { "019a080201030a030503", "019a08000103", "019a08000103", 1 },
            { "019a08020003051302", "019a08020003051302", "019a080200030105130102", 1 },
            { "019a0802ffffffff0f03051302", "019a08020003051302", "019a080200030105130102", 1 },
            { "019a0803010303060800017813051c", "019a0803010303060800017813051c",
              "019a0803010301030604080001781301051c", 1 },
            { "019a0803021305030303001c03", "019a0801021305031c", "019a080102130105031c", 1 },
            { "460101000163", "460101000163", "46010100010163", 99 },
            { "10f1090000", "10f1090000", "10f1090000", 16 },
            { "019a08000102", "019a08000102", "019a08000102", 1 }
        };
        for (size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); i++) {
            char name[96];
            memset(&error, 0, sizeof(error));
            const bool ok = read_hex(&stack, cases[i].in, &error, &left);
            snprintf(name, sizeof(name), "decode %s", cases[i].in);
            check(ok && left == 0U, name);
            snprintf(name, sizeof(name), "re-encode %s", cases[i].in);
            check(strcmp(stack_hex(&stack, false), cases[i].out) == 0, name);
            snprintf(name, sizeof(name), "untrusted re-encode %s", cases[i].in);
            check(strcmp(stack_hex(&stack, true), cases[i].untrusted) == 0, name);
            snprintf(name, sizeof(name), "max stack size of %s", cases[i].in);
            check(mc777_stack_max_size(&stack) == cases[i].max, name);
        }
        McItemStack a, b;
        memset(&a, 0, sizeof(a));
        memset(&b, 0, sizeof(b));
        check(read_hex(&a, "019a08020003051302", &error, NULL)
            && read_hex(&b, "019a0803010303060800017813051c", &error, NULL)
            && !mc777_stack_same_item_same_components(&a, &b), "sisc damage5+repair2 vs multi false");
        check(read_hex(&b, "019a080201030a030503", &error, NULL)
            && read_hex(&a, "019a08000103", &error, NULL)
            && mc777_stack_same_item_same_components(&a, &b), "sisc of equal normalized patches");
        check(read_hex(&a, "019a0801000101", &error, NULL)
            && read_hex(&b, "019a08000102", &error, NULL)
            && !mc777_stack_same_item_same_components(&a, &b), "sisc maxdefault vs !max_damage false");
        check(read_hex(&a, "05010000", &error, NULL)
            && read_hex(&b, "460101000163", &error, NULL)
            && !mc777_stack_same_item_same_components(&a, &b), "sisc plain vs max99 false");
        mc777_stack_clear(&a);
        mc777_stack_clear(&b);
        const unsigned char patch[4] = { 0x01, 0x00, 0x01, 0x63 };
        check(mc777_stack_set(&stack, ID_STONE, 70, patch, sizeof(patch), &error)
            && strcmp(stack_hex(&stack, false), "460101000163") == 0, "stack_set decodes a patch");
    } else {
        skip("patch decode and normalization", "HASH and ITEMDATA");
    }
    mc777_stack_clear(&stack);
}

/* ---- Identifier ---- */

static void test_identifiers(void)
{
    static const struct {
        const char *in, *out; /* out NULL: Identifier.parse throws */
    } cases[] = {
        { "ender_pearl", "minecraft:ender_pearl" }, { ":foo", "minecraft:foo" },
        { "Foo", NULL }, { "a:b:c", NULL }, { "..:x", NULL }, { ".:x", ".:x" },
        { "minecraft:", "minecraft:" },
        { "my-ns.x_1:path/to.thing-2", "my-ns.x_1:path/to.thing-2" },
        { "ns:pa th", NULL }, { "", "minecraft:" }
    };
    for (size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); i++) {
        Mc777InvId id;
        char name[96];
        snprintf(name, sizeof(name), "Identifier.parse(\"%s\")", cases[i].in);
        const bool ok = mc777_inv_id_from_cstr(cases[i].in, &id);
        if (cases[i].out == NULL) {
            check(!ok, name);
            continue;
        }
        char *text = ok ? mc777_inv_id_dup(&id, NULL) : NULL;
        check(text != NULL && strcmp(text, cases[i].out) == 0
            && mc777_inv_id_matches(cases[i].out, &id), name);
        free(text);
    }
}

/* ---- Inventory ---- */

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
        && inventory->items[40].item_id == ID_SHIELD, "setItem(40, shield)");
    check(mc777_inv_item(inventory, 40) == &inventory->items[40], "getItem(40)");
    check(mc777_inv_item(inventory, 43) == NULL && mc777_inv_item(inventory, -1) == NULL,
        "getItem out of range");
    check(mc777_inv_set_item(inventory, 43, &stack, &error), "setItem(43) ignored");
    memset(&error, 0, sizeof(error));
    check(!mc777_inv_set_item(inventory, -1, &stack, &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT, "setItem(-1) throws");

    mc777_inv_set_selected(inventory, 3);
    check(inventory->selected == 3, "setSelectedSlot(3)");
    mc777_inv_set_selected(inventory, 9);
    check(inventory->selected == 3, "setSelectedSlot(9) rejected");
    mc777_inv_set_selected(inventory, -1);
    check(inventory->selected == 3, "setSelectedSlot(-1) rejected");

    check(mc777_stack_set(&stack, ID_STONE, 10, NULL, 0U, &error)
        && mc777_inv_set_item(inventory, 3, &stack, &error), "slot 3 stone x10");
    check(mc777_inv_remove_from_selected(inventory, false, &removed, &error)
        && removed.count == 1 && inventory->items[3].count == 9, "removeFromSelected(false)");
    check(mc777_inv_remove_from_selected(inventory, true, &removed, &error)
        && removed.count == 9 && mc777_stack_is_empty(&inventory->items[3]),
        "removeFromSelected(true)");
    check(mc777_inv_remove_from_selected(inventory, true, &removed, &error)
        && mc777_stack_is_empty(&removed), "removeFromSelected of an empty slot");

    McMenuInfo info;
    memset(&info, 0xff, sizeof(info));
    mc777_inv_menu_info(inventory, &info);
    check(info.container_id == 0 && info.menu_type == MC_MENU_INVENTORY,
        "containerMenu is the InventoryMenu");
    check(mc777_inv_carried(inventory) == &inventory->inventory_menu.carried,
        "carried of the InventoryMenu");
    int32_t value = 0;
    check(!mc777_inv_data(inventory, 0, &value), "InventoryMenu has no data");
    check(mc777_inv_menu_by_id(inventory, 0) == &inventory->inventory_menu
        && mc777_inv_menu_by_id(inventory, 3) == NULL, "menu_by_id");
    check(mc777_inv_slot(inventory, 3, 0) == NULL && mc777_inv_slot(inventory, 0, 46) == NULL,
        "slot lookup out of range");

    mc777_stack_clear(&stack);
    mc777_stack_clear(&removed);
    free_inventory(inventory);
}

/* ---- ItemCooldowns ---- */

static void test_cooldowns(void)
{
    McInventory *inventory = new_inventory(NULL);
    Mc777InvId pearl, group;
    McError error;
    memset(&error, 0, sizeof(error));
    check(mc777_inv_id_from_cstr("ender_pearl", &pearl), "pearl id");

    /* addCooldown(ender_pearl, 3), then percent before each of five ticks */
    static const uint32_t first[5] = { 1065353216U, 1059760811U, 1051372203U, 0U, 0U };
    check(mc777_inv_add_cooldown(inventory, &pearl, 3, &error), "addCooldown 3");
    for (size_t i = 0U; i < 5U; i++) {
        char name[64];
        snprintf(name, sizeof(name), "cooldown percent at tick %u", (unsigned int)i);
        check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl)) == first[i], name);
        mc777_inv_player_tick(inventory);
    }
    check(inventory->cooldown_count == 0U, "expired cooldown removed");
    /* a negative duration stays until the next tick */
    check(mc777_inv_add_cooldown(inventory, &pearl, -2, &error)
        && float_bits(mc777_inv_cooldown_percent(inventory, &pearl)) == 1065353216U,
        "negative duration is on cooldown");
    mc777_inv_player_tick(inventory);
    check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl)) == 0U,
        "negative duration ends after one tick");
    mc777_inv_player_tick(inventory);
    check(mc777_inv_add_cooldown(inventory, &pearl, 7, &error), "addCooldown 7");
    mc777_inv_player_tick(inventory);
    mc777_inv_player_tick(inventory);
    check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl)) == 1060559726U,
        "cooldown 7 after two ticks");
    mc777_inv_remove_cooldown(inventory, &pearl);
    check(float_bits(mc777_inv_cooldown_percent(inventory, &pearl)) == 0U, "removeCooldown");

    /* ClientboundCooldownPacket (minecraft:ender_pearl, 3) and (.., 0) */
    check(apply_hex(inventory, MC777_INV_CB_COOLDOWN,
              "156d696e6563726166743a656e6465725f706561726c03") == MC_ERROR_NONE
        && inventory->cooldown_count == 1U
        && float_bits(mc777_inv_cooldown_percent(inventory, &pearl)) == 1065353216U,
        "cooldown packet adds");
    check(apply_hex(inventory, MC777_INV_CB_COOLDOWN,
              "156d696e6563726166743a656e6465725f706561726c00") == MC_ERROR_NONE
        && inventory->cooldown_count == 0U, "cooldown packet with duration 0 removes");
    check(apply_hex(inventory, MC777_INV_CB_COOLDOWN, "03466f6f03")
        == MC_ERROR_INVALID_PACKET_BODY, "cooldown packet rejects an invalid identifier");
    check(apply_hex(inventory, MC777_INV_CB_COOLDOWN,
              "156d696e6563726166743a656e6465725f706561726c0300") == MC_ERROR_TRAILING_BYTES,
        "cooldown packet rejects trailing bytes");

    if (itemdata_ok) {
        McItemStack stack, empty;
        memset(&stack, 0, sizeof(stack));
        memset(&empty, 0, sizeof(empty));
        check(mc777_stack_set(&stack, ID_ENDER_PEARL, 1, NULL, 0U, &error)
            && mc777_inv_cooldown_group(&stack, &group)
            && mc777_inv_id_matches("minecraft:ender_pearl", &group), "pearl cooldown group");
        check(mc777_inv_add_cooldown(inventory, &pearl, 3, &error)
            && mc777_inv_on_cooldown(inventory, &stack), "pearl on cooldown");
        check(mc777_inv_id_from_cstr("minecraft:air", &group)
            && mc777_inv_add_cooldown(inventory, &group, 5, &error)
            && mc777_inv_on_cooldown(inventory, &empty), "air group covers empty stacks");
        mc777_stack_clear(&stack);
    } else {
        skip("cooldown groups of item stacks", "ITEMDATA");
    }
    if (hash_ok && itemdata_ok) {
        McItemStack stack;
        memset(&stack, 0, sizeof(stack));
        /* pearl with UseCooldown(1.0F, test:group) */
        check(read_hex(&stack, "01f10901001a3f800000010a746573743a67726f7570", &error, NULL)
            && mc777_inv_cooldown_group(&stack, &group)
            && mc777_inv_id_matches("test:group", &group), "USE_COOLDOWN group");
        mc777_stack_clear(&stack);
    } else {
        skip("USE_COOLDOWN cooldown groups", "HASH and ITEMDATA");
    }
    free_inventory(inventory);
}

/* ---- clientbound PLAY packets ---- */

static void test_player_packets(void)
{
    McInventory *inventory = new_inventory(NULL);

    check(apply_hex(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY, "2801a60b0000") == MC_ERROR_NONE
        && inventory->items[40].item_id == ID_SHIELD && inventory->items[40].count == 1,
        "set_player_inventory 40 shield");
    check(apply_hex(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY, "2b03010000") == MC_ERROR_NONE,
        "set_player_inventory 43 ignored");
    check(apply_hex(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY, "ffffffff0f03010000")
        == MC_ERROR_INVALID_PACKET_BODY, "set_player_inventory -1 throws");
    check(apply_hex(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY, "280000")
        == MC_ERROR_TRAILING_BYTES, "set_player_inventory trailing byte");
    check(apply_hex(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY, "2801") == MC_ERROR_INVALID_PACKET_BODY,
        "set_player_inventory truncated");
    check(inventory->items[40].item_id == ID_SHIELD, "failed packets keep slot 40");
    check(apply_hex(inventory, MC777_INV_CB_SET_PLAYER_INVENTORY, "2800") == MC_ERROR_NONE
        && mc777_stack_is_empty(&inventory->items[40]), "set_player_inventory clears");

    check(apply_hex(inventory, MC777_INV_CB_SET_HELD_SLOT, "05") == MC_ERROR_NONE
        && inventory->selected == 5, "set_held_slot 5");
    check(apply_hex(inventory, MC777_INV_CB_SET_HELD_SLOT, "09") == MC_ERROR_NONE
        && inventory->selected == 5, "set_held_slot 9 ignored");
    check(apply_hex(inventory, MC777_INV_CB_SET_HELD_SLOT, "ffffffff0f") == MC_ERROR_NONE
        && inventory->selected == 5, "set_held_slot -1 ignored");
    check(mc777_inv_apply_packet(inventory, MC777_INV_CB_SET_HELD_SLOT, NULL, 0U, NULL) == false,
        "set_held_slot without a body fails");
    check(apply_hex(inventory, 0x7f, "0102") == MC_ERROR_NONE, "unknown packet ignored");

    /* container packets addressed to no open menu are ignored */
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, "0703000202010000") == MC_ERROR_NONE,
        "set_slot for a closed container ignored");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, "0901010101000000") == MC_ERROR_NONE,
        "set_content for a closed container ignored");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_DATA, "070001fffd") == MC_ERROR_NONE,
        "set_data for a closed container ignored");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_DATA, "0000000005")
        == MC_ERROR_INVALID_PACKET_BODY, "set_data on the InventoryMenu throws");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, "0003002e02010000")
        == MC_ERROR_INVALID_PACKET_BODY, "set_slot 46 of the InventoryMenu throws");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, "0003ffff02010000")
        == MC_ERROR_INVALID_PACKET_BODY, "set_slot -1 of the InventoryMenu throws");
    {
        char hex[256] = "00092f";
        for (int i = 0; i < 48; i++) strcat(hex, "00");
        check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, hex)
            == MC_ERROR_INVALID_PACKET_BODY, "set_content of 47 items for 46 slots throws");
    }
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, "0009ffffffff0f00")
        == MC_ERROR_INVALID_PACKET_BODY, "set_content negative count");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, "000905")
        == MC_ERROR_INVALID_PACKET_BODY, "set_content count past the body");
    check(apply_hex(inventory, MC777_INV_CB_OPEN_SCREEN, "071908000944697370656e736572")
        == MC_ERROR_INVALID_PACKET_BODY, "open_screen menu type 25 throws");
    check(apply_hex(inventory, MC777_INV_CB_OPEN_SCREEN, "070600")
        == MC_ERROR_INVALID_PACKET_BODY, "open_screen END title throws");

    /* an open menu with three data slots (container 7) */
    inventory->menu_open = true;
    inventory->open_menu.container_id = 7;
    inventory->open_menu.menu_type = MC_MENU_GENERIC_3X3;
    inventory->open_menu.slot_count = 45;
    inventory->open_menu.data_count = 3;
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_DATA, "070001fffd") == MC_ERROR_NONE,
        "set_data index 1 of container 7");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_DATA, "0700030001")
        == MC_ERROR_INVALID_PACKET_BODY, "set_data index 3 throws");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_DATA, "080003fffd") == MC_ERROR_NONE,
        "set_data for another container ignored");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, "07030063020100" "00")
        == MC_ERROR_INVALID_PACKET_BODY, "set_slot 99 of container 7 throws");
    McMenuInfo info;
    mc777_inv_menu_info(inventory, &info);
    check(info.container_id == 7 && info.menu_type == MC_MENU_GENERIC_3X3 && info.slot_count == 45
        && info.data_count == 3, "menu_info of the open menu");
    check(mc777_inv_carried(inventory) == &inventory->open_menu.carried, "carried of the open menu");
    inventory->menu_open = false;
    memset(&inventory->open_menu, 0, sizeof(inventory->open_menu));

    free_inventory(inventory);
}

static void test_merchant_offers(void)
{
    McInventory *inventory = new_inventory(NULL);
    static const char offers_hex[] =
        "0502f507030006ab0800000137020000000000020000000c00000005000000003d4ccccd00000000"
        "f5070100010100000001000000040000000400000001fffffffe3e4ccccd00000000"
        "03460100";

    /* ignored while no merchant menu is open */
    check(apply_hex(inventory, MC777_INV_CB_MERCHANT_OFFERS, offers_hex) == MC_ERROR_NONE
        && inventory->open_menu.offers == NULL, "merchant_offers without a merchant menu");
    inventory->menu_open = true;
    inventory->open_menu.container_id = 5;
    inventory->open_menu.menu_type = MC_MENU_GENERIC_3X3;
    check(apply_hex(inventory, MC777_INV_CB_MERCHANT_OFFERS, offers_hex) == MC_ERROR_NONE
        && inventory->open_menu.offers == NULL, "merchant_offers for a non merchant menu");
    inventory->open_menu.menu_type = MC_MENU_MERCHANT;
    check(apply_hex(inventory, MC777_INV_CB_MERCHANT_OFFERS, offers_hex) == MC_ERROR_NONE,
        "merchant_offers applied");
    const Mc777Menu *menu = &inventory->open_menu;
    check(menu->offer_count == 2U, "two offers");
    if (menu->offer_count == 2U) {
        const Mc777MerchantOffer *a = &menu->offers[0], *b = &menu->offers[1];
        check(a->cost_a.item_id == ID_EMERALD && a->cost_a.count == 3 && a->cost_a.components == NULL,
            "offer 0 cost A emerald x3");
        check(a->cost_b.item_id == ID_DIRT && a->cost_b.count == 2, "offer 0 cost B dirt x2");
        check(strcmp(stack_hex(&a->result, false), "06ab080000") == 0, "offer 0 result bread x6");
        check(a->uses == 2 && a->max_uses == 12 && a->xp == 5 && a->special_price_diff == 0
            && a->demand == 0 && float_bits(a->price_multiplier) == 1028443341U && !a->out_of_stock,
            "offer 0 fields");
        check(b->cost_a.item_id == ID_EMERALD && b->cost_a.count == 1
            && mc777_stack_is_empty(&b->cost_b), "offer 1 costs");
        check(strcmp(stack_hex(&b->result, false), "01010000") == 0, "offer 1 result stone");
        check(b->uses == 4 && b->max_uses == 4 && b->xp == 1 && b->special_price_diff == -2
            && b->demand == 0 && float_bits(b->price_multiplier) == 1045220557U && b->out_of_stock,
            "offer 1 fields");
    }
    check(menu->merchant_level == 3 && menu->merchant_xp == 70 && menu->merchant_show_progress
        && !menu->merchant_can_restock, "merchant level, xp and flags");

    /* setToOutOfStock: uses becomes maxUses (wire uses 1 of 4, demand 7) */
    check(apply_hex(inventory, MC777_INV_CB_MERCHANT_OFFERS,
              "0501f5070100010100000001000000010000000400000001fffffffe3e4ccccd0000000703460100")
        == MC_ERROR_NONE && menu->offer_count == 1U && menu->offers[0].uses == 4
        && menu->offers[0].max_uses == 4 && menu->offers[0].demand == 7 && menu->offers[0].out_of_stock,
        "exhausted offer uses become max uses");
    /* ItemStack.STREAM_CODEC refuses an empty result */
    check(apply_hex(inventory, MC777_INV_CB_MERCHANT_OFFERS,
              "0501f50701000000000000010000000400000001fffffffe3e4ccccd0000000703460100")
        == MC_ERROR_INVALID_PACKET_BODY && menu->offer_count == 1U, "empty result rejected");
    check(apply_hex(inventory, MC777_INV_CB_MERCHANT_OFFERS, "05ffffffff0f03460100")
        == MC_ERROR_INVALID_PACKET_BODY, "negative offer count rejected");
    free_inventory(inventory);
}

static void test_tags_and_recipes(void)
{
    McInventory *inventory = new_inventory(NULL);
    static const char recipes_hex[] =
        "02176d696e6563726166743a6675726e6163655f696e70757402a30101196d696e6563726166743a"
        "62726577696e675f72656167656e7401370203010204e30200106d696e6563726166743a706c616e"
        "6b730a0600010904010600106d696e6563726166743a706c616e6b73053703000003020003070000";

    /* the planks tag the recipes name does not exist yet */
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, recipes_hex) == MC_ERROR_INVALID_PACKET_BODY,
        "update_recipes with an unknown item tag throws");

    check(apply_hex(inventory, MC777_INV_CB_UPDATE_TAGS,
              "020e6d696e6563726166743a6974656d02106d696e6563726166743a706c616e6b73023f88270b"
              "746573743a73746f6e65730201020f6d696e6563726166743a626c6f636b010e6d696e656372"
              "6166743a6c6f6773012e") == MC_ERROR_NONE, "update_tags");
    check(mc777_inv_tag_contains(inventory, "minecraft:item", "minecraft:planks", ID_OAK_PLANKS)
        && !mc777_inv_tag_contains(inventory, "minecraft:item", "minecraft:planks", 64)
        && mc777_inv_tag_contains(inventory, "minecraft:item", "test:stones", ID_GRANITE)
        && mc777_inv_tag_contains(inventory, "item", "planks", ID_OAK_PLANKS)
        && mc777_inv_tag_contains(inventory, "minecraft:block", "minecraft:logs", 46),
        "tag membership");

    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, recipes_hex) == MC_ERROR_NONE,
        "update_recipes");
    check(inventory->recipe_sets[MC777_RECIPE_SET_FURNACE_INPUT].present
        && mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_FURNACE_INPUT, ID_OAK_LOG)
        && mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_FURNACE_INPUT, ID_STONE)
        && !mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_FURNACE_INPUT, ID_DIRT),
        "furnace_input set");
    check(mc777_inv_recipe_set_contains(inventory, MC777_RECIPE_SET_BREWING_REAGENT, ID_DIRT)
        && !inventory->recipe_sets[MC777_RECIPE_SET_SMOKER_INPUT].present, "brewing_reagent set");
    check(inventory->stonecutter_count == 2U, "two stonecutter inputs");
    if (inventory->stonecutter_count == 2U) {
        McItemStack stack, empty;
        McError error;
        memset(&stack, 0, sizeof(stack));
        memset(&empty, 0, sizeof(empty));
        memset(&error, 0, sizeof(error));
        check(inventory->stonecutter[0].tag == NULL && inventory->stonecutter[0].count == 2U
            && inventory->stonecutter[0].items[0] == ID_STONE
            && inventory->stonecutter[0].items[1] == ID_GRANITE, "stonecutter 0 items");
        check(inventory->stonecutter[1].tag != NULL
            && strcmp(inventory->stonecutter[1].tag, "minecraft:planks") == 0, "stonecutter 1 tag");
        check(mc777_stack_set(&stack, ID_STONE, 1, NULL, 0U, &error)
            && mc777_inv_ingredient_test(inventory, &inventory->stonecutter[0], &stack)
            && !mc777_inv_ingredient_test(inventory, &inventory->stonecutter[1], &stack),
            "stone matches stonecutter 0 only");
        check(mc777_stack_set(&stack, ID_OAK_PLANKS, 1, NULL, 0U, &error)
            && mc777_inv_ingredient_test(inventory, &inventory->stonecutter[1], &stack)
            && !mc777_inv_ingredient_test(inventory, &inventory->stonecutter[1], &empty),
            "planks match the tag ingredient");
        mc777_stack_clear(&stack);
    }
    /* an Ingredient may be neither empty nor contain air */
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, "00010100") == MC_ERROR_INVALID_PACKET_BODY
        && inventory->stonecutter_count == 2U, "empty ingredient rejected");
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, "0001020000") == MC_ERROR_INVALID_PACKET_BODY,
        "air ingredient rejected");
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, "0001020104") == MC_ERROR_INVALID_PACKET_BODY,
        "truncated slot display rejected");
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, "000102010b") == MC_ERROR_INVALID_PACKET_BODY,
        "slot display type 11 rejected");
    /* smithing_trim with a pattern reference while no trim pattern was synced */
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, "0001020108000001") == MC_ERROR_INVALID_PACKET_BODY,
        "trim pattern reference without a registry rejected");
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_RECIPES, "0000") == MC_ERROR_NONE
        && inventory->stonecutter_count == 0U
        && !inventory->recipe_sets[MC777_RECIPE_SET_FURNACE_INPUT].present, "empty update_recipes");

    /* the PLAY update_tags replaces the item registry tags only */
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_TAGS,
              "010e6d696e6563726166743a6974656d010e6d696e6563726166743a6c6f677301a301") == MC_ERROR_NONE
        && !mc777_inv_tag_contains(inventory, "minecraft:item", "minecraft:planks", ID_OAK_PLANKS)
        && mc777_inv_tag_contains(inventory, "minecraft:item", "minecraft:logs", ID_OAK_LOG)
        && mc777_inv_tag_contains(inventory, "minecraft:block", "minecraft:logs", 46),
        "update_tags replaces per registry");
    check(apply_hex(inventory, MC777_INV_CB_UPDATE_TAGS, "010e6d696e6563726166743a6974656d01")
        == MC_ERROR_INVALID_PACKET_BODY
        && mc777_inv_tag_contains(inventory, "minecraft:item", "minecraft:logs", ID_OAK_LOG),
        "truncated update_tags changes nothing");
    free_inventory(inventory);
}

static void test_configuration(void)
{
    McInventory *inventory = new_inventory(NULL);
    static const char registry_hex[] =
        "156d696e6563726166743a656e6368616e746d656e7403136d696e6563726166743a73686172706e6573"
        "7300116d696e6563726166743a72697074696465000b746573743a637573746f6d010a00";

    check(inventory->enabled_features == MC777_FEATURE_VANILLA, "FeatureFlags.DEFAULT_FLAGS");
    check(apply_config_hex(inventory, MC777_INV_CFG_UPDATE_ENABLED_FEATURES,
              "03116d696e6563726166743a76616e696c6c61196d696e6563726166743a74726164655f72656261"
              "6c616e63650c746573743a756e6b6e6f776e") == MC_ERROR_NONE
        && inventory->enabled_features == (MC777_FEATURE_VANILLA | MC777_FEATURE_TRADE_REBALANCE),
        "update_enabled_features");
    check(apply_config_hex(inventory, MC777_INV_CFG_UPDATE_ENABLED_FEATURES, "00") == MC_ERROR_NONE
        && inventory->enabled_features == 0U, "empty update_enabled_features");
    check(mc777_inv_item_enabled(inventory, ID_AIR), "air is always enabled");
    inventory->enabled_features = MC777_FEATURE_VANILLA;

    check(apply_config_hex(inventory, MC777_INV_CFG_REGISTRY_DATA, registry_hex) == MC_ERROR_NONE,
        "registry_data");
    const char *key0 = mc777_inv_registry_key(inventory, "minecraft:enchantment", 0);
    const char *key1 = mc777_inv_registry_key(inventory, "minecraft:enchantment", 1);
    const char *key2 = mc777_inv_registry_key(inventory, "enchantment", 2);
    check(key0 != NULL && strcmp(key0, "minecraft:sharpness") == 0
        && key1 != NULL && strcmp(key1, "minecraft:riptide") == 0
        && key2 != NULL && strcmp(key2, "test:custom") == 0
        && mc777_inv_registry_key(inventory, "minecraft:enchantment", 3) == NULL,
        "registry_data keys in order");
    check(apply_config_hex(inventory, MC777_INV_CFG_REGISTRY_DATA, registry_hex) == MC_ERROR_NONE
        && mc777_inv_registry_size(inventory, "minecraft:enchantment") == 6U,
        "registry_data appends");
    check(apply_config_hex(inventory, MC777_INV_CFG_REGISTRY_DATA,
              "156d696e6563726166743a656e6368616e746d656e7401136d696e6563726166743a73686172706e657373"
              "0100") == MC_ERROR_INVALID_PACKET_BODY, "registry_data rejects an END tag");
    check(apply_config_hex(inventory, MC777_INV_CFG_UPDATE_TAGS,
              "010e6d696e6563726166743a6974656d01106d696e6563726166743a706c616e6b73013f")
        == MC_ERROR_NONE
        && mc777_inv_tag_contains(inventory, "minecraft:item", "minecraft:planks", ID_OAK_PLANKS),
        "configuration update_tags");
    check(apply_config_hex(inventory, 0x7f, "") == MC_ERROR_NONE, "unknown configuration packet");

    if (hash_ok) {
        McItemStack trident;
        memset(&trident, 0, sizeof(trident));
        static const struct {
            const char *patch;
            uint32_t bits;
        } spins[] = {
            { "01000d010103", 1077936128U },   /* riptide 3: 3.0F */
            { "01000d010101", 1069547520U },   /* riptide 1: 1.5F */
            { "01000d010102", 1074790400U },   /* riptide 2: 2.25F */
            { "01000d0101ff01", 1128267776U }, /* riptide 255: 192.0F */
            { "01000d010003", 0U }             /* sharpness 3 */
        };
        for (size_t i = 0U; i < sizeof(spins) / sizeof(spins[0]); i++) {
            char name[64];
            snprintf(name, sizeof(name), "spin attack strength of %s", spins[i].patch);
            attach_patch(&trident, ID_TRIDENT, 1, spins[i].patch);
            check(float_bits(mc777_inv_spin_attack_strength(inventory, &trident)) == spins[i].bits,
                name);
        }
        mc777_stack_clear(&trident);
    } else {
        skip("riptide spin attack strength", "HASH");
    }

    mc777_inv_configuration_start(inventory);
    check(mc777_inv_registry_size(inventory, "minecraft:enchantment") == 0U
        && mc777_inv_tag_contains(inventory, "minecraft:item", "minecraft:planks", ID_OAK_PLANKS),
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

static void test_equipment(void)
{
    McLocalPlayer *player = calloc(1U, sizeof(*player));
    if (player == NULL) exit(2);
    McInventory *inventory = new_inventory(player);
    McError error;
    memset(&error, 0, sizeof(error));
    static const struct {
        int32_t slot, item;
    } fill[] = {
        { 2, ID_DIAMOND_SWORD }, { MC777_INV_SLOT_FEET, ID_NETHERITE_BOOTS },
        { MC777_INV_SLOT_CHEST, ID_ELYTRA }, { MC777_INV_SLOT_HEAD, ID_CARVED_PUMPKIN },
        { MC777_INV_SLOT_OFFHAND, ID_SHIELD }, { MC777_INV_SLOT_BODY, ID_WOLF_ARMOR },
        { MC777_INV_SLOT_SADDLE, ID_SADDLE }
    };
    for (size_t i = 0U; i < sizeof(fill) / sizeof(fill[0]); i++) {
        check(mc777_stack_set(&inventory->items[fill[i].slot], fill[i].item, 1, NULL, 0U, &error),
            "equipment fixture");
    }
    inventory->selected = 2;
    mc777_inv_sync_equipment(inventory);
    const Mc777ItemStack *equipment = player->living.equipment;
    static const struct {
        int slot;
        int32_t item, max_damage;
        int8_t equippable;
        bool glider;
    } expected[] = {
        { MC777_SLOT_MAINHAND, ID_DIAMOND_SWORD, 1561, -1, false },
        { MC777_SLOT_OFFHAND, ID_SHIELD, 336, MC777_SLOT_OFFHAND, false },
        { MC777_SLOT_FEET, ID_NETHERITE_BOOTS, 481, MC777_SLOT_FEET, false },
        { MC777_SLOT_LEGS, 0, 0, -1, false },
        { MC777_SLOT_CHEST, ID_ELYTRA, 432, MC777_SLOT_CHEST, true },
        { MC777_SLOT_HEAD, ID_CARVED_PUMPKIN, 0, MC777_SLOT_HEAD, false },
        { MC777_SLOT_BODY, ID_WOLF_ARMOR, 64, MC777_SLOT_BODY, false },
        { MC777_SLOT_SADDLE, ID_SADDLE, 0, MC777_SLOT_SADDLE, false }
    };
    for (size_t i = 0U; i < sizeof(expected) / sizeof(expected[0]); i++) {
        const Mc777ItemStack *view = &equipment[expected[i].slot];
        char name[64];
        snprintf(name, sizeof(name), "equipment slot %d", expected[i].slot);
        check(view->item_id == expected[i].item && view->count == (expected[i].item != 0 ? 1 : 0)
            && view->max_damage == expected[i].max_damage && view->damage == 0
            && view->equippable_slot == expected[i].equippable && view->glider == expected[i].glider
            && !view->unbreakable && float_bits(view->use_speed_multiplier) == float_bits(0.2F)
            && float_bits(view->spin_attack_strength) == 0U, name);
    }
    inventory->selected = 0;
    mc777_inv_sync_equipment(inventory);
    check(equipment[MC777_SLOT_MAINHAND].item_id == 0
        && equipment[MC777_SLOT_MAINHAND].equippable_slot == -1, "empty main hand");

    if (hash_ok) {
        /* elytra with damage 431 and !glider; pumpkin made unbreakable */
        attach_patch(&inventory->items[MC777_INV_SLOT_CHEST], ID_ELYTRA, 1, "010103af0322");
        attach_patch(&inventory->items[MC777_INV_SLOT_HEAD], ID_CARVED_PUMPKIN, 1, "010004");
        mc777_inv_sync_equipment(inventory);
        check(equipment[MC777_SLOT_CHEST].damage == 431 && !equipment[MC777_SLOT_CHEST].glider,
            "patched elytra");
        check(equipment[MC777_SLOT_HEAD].unbreakable, "patched unbreakable");
    } else {
        skip("patched equipment components", "HASH");
    }
    free_inventory(inventory);
    free(player);
}

/* ---- paths through MENUS-A and GAMEMODE ---- */

static void test_menu_paths(void)
{
    if (!menus_ok) {
        skip("container_set_content/set_slot/set_cursor/open_screen/mount/login/respawn", "MENUS-A");
        return;
    }
    McInventory *inventory = new_inventory(NULL);
    char hex[512];
    strcpy(hex, "00092e");
    for (int i = 0; i < 36; i++) strcat(hex, "00");
    strcat(hex, "019a080000");
    for (int i = 37; i < 45; i++) strcat(hex, "00");
    strcat(hex, "01a60b0000");
    strcat(hex, "01370000");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_CONTENT, hex) == MC_ERROR_NONE,
        "set_content of the InventoryMenu");
    check(inventory->items[0].item_id == ID_DIAMOND_SWORD
        && inventory->items[MC777_INV_SLOT_OFFHAND].item_id == ID_SHIELD,
        "menu slot 36 is hotbar 0 and slot 45 the offhand");
    check(mc777_inv_carried(inventory)->item_id == ID_DIRT, "set_content carried");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, "0003002402010000") == MC_ERROR_NONE
        && inventory->items[0].item_id == ID_STONE && inventory->items[0].count == 2,
        "set_slot 36 of the InventoryMenu");
    check(apply_hex(inventory, MC777_INV_CB_SET_CURSOR_ITEM, "07370000") == MC_ERROR_NONE
        && mc777_inv_carried(inventory)->count == 7, "set_cursor_item");
    check(apply_hex(inventory, MC777_INV_CB_OPEN_SCREEN, "070608000944697370656e736572") == MC_ERROR_NONE
        && inventory->menu_open && inventory->open_menu.container_id == 7
        && inventory->open_menu.menu_type == MC_MENU_GENERIC_3X3, "open_screen generic_3x3");
    check(apply_hex(inventory, MC777_INV_CB_CONTAINER_SET_SLOT, "0703000202010000") == MC_ERROR_NONE,
        "set_slot of the dispenser");
    if (gm_ok) {
        check(apply_hex(inventory, MC777_INV_CB_CONTAINER_CLOSE, "07") == MC_ERROR_NONE
            && !inventory->menu_open, "container_close");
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
