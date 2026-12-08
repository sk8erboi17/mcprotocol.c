/* MEDIUM itemdata tests: the GENERATED-777-ITEMS and GENERATED-777-LIGHT
 * slots (item keys, classes and prototype components, data component
 * types, static registry keys, vanilla enchantment definitions, block state
 * light properties and face occlusion) against values printed by Mojang
 * 26.3 code.
 *
 * Every expected value between BEGIN SAMPLES and END SAMPLES is printed by
 * tools/medium_extractor/run.sh --samples (PrintItemsLightSamples.java),
 * which reads them from the game at run time, independently of the
 * extractor and of schema/derived/777-items-light.json: sampled entries plus
 * FNV-1a 64 digests over whole tables, so every item prototype, registry
 * key, enchantment definition and block state light record is checked.
 * Refresh the block by pasting that output after a game update.
 *
 * The light data checks live here rather than in the light_data_checks
 * function of tests/medium_light_test.c, which the LIGHT task edits at the
 * same time.
 *
 * The test includes api.c to reach the static internals and is not linked
 * with a second copy (Makefile), so it needs no shadow defines. */
#include "api.c"

#include <stdio.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium itemdata (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL medium itemdata: %s\n", what);
        failures++;
    }
}

static void check_at(bool condition, const char *what, const char *where)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL medium itemdata: %s (%s)\n", what, where);
        failures++;
    }
}

typedef struct {
    const char *key;
    int32_t id;
    int32_t item_class;            /* MC777_ITEM_CLASS_* of item.getClass() */
    int32_t block;                 /* BlockItem.getBlock id, -1 */
    int fits;                      /* Item.canFitInsideContainerItems */
    uint32_t features;             /* requiredFeatures as MC777_FEATURE_* bits */
} SampleItem;

typedef struct {
    const char *item;
    int32_t type;
    int present;
    size_t size;
    const char *bytes;             /* DataComponentType.streamCodec() bytes */
} SampleComponent;

typedef struct {
    const char *name;
    int32_t count;
    const char *first;
    const char *last;
    uint64_t digest;               /* FNV-1a 64 over every key and its NUL, in id order */
} SampleRegistry;

typedef struct {
    const char *key;
    int32_t max_level;
    int32_t anvil_cost;
    int32_t weight;
    const char *supported_items;
    const char *primary_items;
    const char *exclusive_set;
    uint32_t slots;
} SampleEnchantment;

typedef struct {
    int32_t state;
    int emission;
    int dampening;
    unsigned flags;                /* 1 canOcclude, 2 useShapeForLightOcclusion, 4 propagatesSkylightDown */
    int faces[6];                  /* per Direction: 0 empty, 1 full block, 2 partial */
} SampleLight;

typedef struct {
    int32_t state_a;
    int direction_a;
    int32_t state_b;
    int direction_b;
    int occludes;                  /* Shapes.faceShapeOccludes(a.getFaceOcclusionShape(da), b.getFaceOcclusionShape(db)) */
} SampleOcclusion;

/* ---- BEGIN SAMPLES: printed by tools/medium_extractor/run.sh --samples (Mojang 26.3 code) ---- */
static const SampleItem sample_items[] = {
    {"minecraft:air", 0, MC777_ITEM_CLASS_AIR_ITEM, -1, 1, 0x1U},
    {"minecraft:stone", 1, MC777_ITEM_CLASS_BLOCK_ITEM, 1, 1, 0x1U},
    {"minecraft:diamond_sword", 1050, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:shield", 1446, MC777_ITEM_CLASS_SHIELD_ITEM, -1, 1, 0x1U},
    {"minecraft:elytra", 974, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:potion", 1271, MC777_ITEM_CLASS_POTION_ITEM, -1, 1, 0x1U},
    {"minecraft:written_book", 1372, MC777_ITEM_CLASS_WRITTEN_BOOK_ITEM, -1, 1, 0x1U},
    {"minecraft:shulker_box", 656, MC777_ITEM_CLASS_BLOCK_ITEM, 735, 0, 0x1U},
    {"minecraft:bundle", 1153, MC777_ITEM_CLASS_BUNDLE_ITEM, -1, 1, 0x1U},
    {"minecraft:lapis_lazuli", 1014, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:bucket", 1128, MC777_ITEM_CLASS_BUCKET_ITEM, -1, 1, 0x1U},
    {"minecraft:coal", 1010, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:blaze_powder", 1274, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:white_banner", 1417, MC777_ITEM_CLASS_BANNER_ITEM, 617, 1, 0x1U},
    {"minecraft:music_disc_13", 1460, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:wooden_spear", 1447, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:iron_axe", 1048, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:turtle_helmet", 1001, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:goat_horn", 1504, MC777_ITEM_CLASS_INSTRUMENT_ITEM, -1, 1, 0x1U},
    {"minecraft:splash_potion", 1442, MC777_ITEM_CLASS_SPLASH_POTION_ITEM, -1, 1, 0x1U},
    {"minecraft:crossbow", 1491, MC777_ITEM_CLASS_CROSSBOW_ITEM, -1, 1, 0x1U},
    {"minecraft:enchanted_book", 1395, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
    {"minecraft:totem_of_undying", 1454, MC777_ITEM_CLASS_ITEM, -1, 1, 0x1U},
};

static const SampleComponent sample_components[] = {
    {"minecraft:air", 1, 1, 1, "\x40"}, /* minecraft:max_stack_size */
    {"minecraft:air", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:air", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:air", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:air", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:air", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:air", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:air", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:air", 9, 1, 35, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x13\x62\x6c\x6f\x63\x6b\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x61\x69\x72\x00"}, /* minecraft:item_name */
    {"minecraft:air", 10, 1, 14, "\x0d\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x61\x69\x72"}, /* minecraft:item_model */
    {"minecraft:air", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:air", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:air", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:air", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:air", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:air", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:air", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:air", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:air", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:air", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:air", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:air", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:air", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:air", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:stone", 1, 1, 1, "\x40"}, /* minecraft:max_stack_size */
    {"minecraft:stone", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:stone", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:stone", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:stone", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:stone", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:stone", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:stone", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:stone", 9, 1, 37, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x15\x62\x6c\x6f\x63\x6b\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x73\x74\x6f\x6e\x65\x00"}, /* minecraft:item_name */
    {"minecraft:stone", 10, 1, 16, "\x0f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x73\x74\x6f\x6e\x65"}, /* minecraft:item_model */
    {"minecraft:stone", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:stone", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:stone", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:stone", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:stone", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:stone", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:stone", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:stone", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:stone", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:stone", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:stone", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:stone", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:stone", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:stone", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:diamond_sword", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:diamond_sword", 2, 1, 2, "\x99\x0c"}, /* minecraft:max_damage */
    {"minecraft:diamond_sword", 3, 1, 1, "\x00"}, /* minecraft:damage */
    {"minecraft:diamond_sword", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:diamond_sword", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:diamond_sword", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:diamond_sword", 31, 1, 1, "\x0a"}, /* minecraft:enchantable */
    {"minecraft:diamond_sword", 33, 1, 34, "\x00\x20\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x64\x69\x61\x6d\x6f\x6e\x64\x5f\x74\x6f\x6f\x6c\x5f\x6d\x61\x74\x65\x72\x69\x61\x6c\x73"}, /* minecraft:repairable */
    {"minecraft:diamond_sword", 9, 1, 44, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1c\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x64\x69\x61\x6d\x6f\x6e\x64\x5f\x73\x77\x6f\x72\x64\x00"}, /* minecraft:item_name */
    {"minecraft:diamond_sword", 10, 1, 24, "\x17\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x64\x69\x61\x6d\x6f\x6e\x64\x5f\x73\x77\x6f\x72\x64"}, /* minecraft:item_model */
    {"minecraft:diamond_sword", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:diamond_sword", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:diamond_sword", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:diamond_sword", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:diamond_sword", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:diamond_sword", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:diamond_sword", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:diamond_sword", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:diamond_sword", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:diamond_sword", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:diamond_sword", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:diamond_sword", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:diamond_sword", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:diamond_sword", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:shield", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:shield", 2, 1, 2, "\xd0\x02"}, /* minecraft:max_damage */
    {"minecraft:shield", 3, 1, 1, "\x00"}, /* minecraft:damage */
    {"minecraft:shield", 32, 1, 12, "\x05\x47\x00\x00\x00\x01\x00\x01\x00\x00\xa8\x0b"}, /* minecraft:equippable */
    {"minecraft:shield", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:shield", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:shield", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:shield", 33, 1, 33, "\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x77\x6f\x6f\x64\x65\x6e\x5f\x74\x6f\x6f\x6c\x5f\x6d\x61\x74\x65\x72\x69\x61\x6c\x73"}, /* minecraft:repairable */
    {"minecraft:shield", 9, 1, 37, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x15\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x73\x68\x69\x65\x6c\x64\x00"}, /* minecraft:item_name */
    {"minecraft:shield", 10, 1, 17, "\x10\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x73\x68\x69\x65\x6c\x64"}, /* minecraft:item_model */
    {"minecraft:shield", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:shield", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:shield", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:shield", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:shield", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:shield", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:shield", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:shield", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:shield", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:shield", 37, 1, 68, "\x3e\x80\x00\x00\x3f\x80\x00\x00\x01\x42\xb4\x00\x00\x00\x00\x00\x00\x00\x3f\x80\x00\x00\x40\x40\x00\x00\x3f\x80\x00\x00\x3f\x80\x00\x00\x01\x00\x19\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x62\x79\x70\x61\x73\x73\x65\x73\x5f\x73\x68\x69\x65\x6c\x64\x01\xb4\x0b\x01\xb5\x0b"}, /* minecraft:blocks_attacks */
    {"minecraft:shield", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:shield", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:shield", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:shield", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:elytra", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:elytra", 2, 1, 2, "\xb0\x03"}, /* minecraft:max_damage */
    {"minecraft:elytra", 3, 1, 1, "\x00"}, /* minecraft:damage */
    {"minecraft:elytra", 32, 1, 29, "\x03\x46\x01\x10\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x65\x6c\x79\x74\x72\x61\x00\x00\x01\x01\x00\x00\x00\xa8\x0b"}, /* minecraft:equippable */
    {"minecraft:elytra", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:elytra", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:elytra", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:elytra", 33, 1, 3, "\x02\xcd\x07"}, /* minecraft:repairable */
    {"minecraft:elytra", 9, 1, 37, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x15\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x65\x6c\x79\x74\x72\x61\x00"}, /* minecraft:item_name */
    {"minecraft:elytra", 10, 1, 17, "\x10\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x65\x6c\x79\x74\x72\x61"}, /* minecraft:item_model */
    {"minecraft:elytra", 34, 1, 0, ""}, /* minecraft:glider */
    {"minecraft:elytra", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:elytra", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:elytra", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:elytra", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:elytra", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:elytra", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:elytra", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:elytra", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:elytra", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:elytra", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:elytra", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:elytra", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:elytra", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:potion", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:potion", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:potion", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:potion", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:potion", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:potion", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:potion", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:potion", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:potion", 9, 1, 37, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x15\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x70\x6f\x74\x69\x6f\x6e\x00"}, /* minecraft:item_name */
    {"minecraft:potion", 10, 1, 17, "\x10\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x70\x6f\x74\x69\x6f\x6e"}, /* minecraft:item_model */
    {"minecraft:potion", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:potion", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:potion", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:potion", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:potion", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:potion", 53, 1, 4, "\x00\x00\x00\x00"}, /* minecraft:potion_contents */
    {"minecraft:potion", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:potion", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:potion", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:potion", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:potion", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:potion", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:potion", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:potion", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:written_book", 1, 1, 1, "\x10"}, /* minecraft:max_stack_size */
    {"minecraft:written_book", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:written_book", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:written_book", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:written_book", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:written_book", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:written_book", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:written_book", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:written_book", 9, 1, 43, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1b\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x77\x72\x69\x74\x74\x65\x6e\x5f\x62\x6f\x6f\x6b\x00"}, /* minecraft:item_name */
    {"minecraft:written_book", 10, 1, 23, "\x16\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x77\x72\x69\x74\x74\x65\x6e\x5f\x62\x6f\x6f\x6b"}, /* minecraft:item_model */
    {"minecraft:written_book", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:written_book", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:written_book", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:written_book", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:written_book", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:written_book", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:written_book", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:written_book", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:written_book", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:written_book", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:written_book", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:written_book", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:written_book", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:written_book", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:shulker_box", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:shulker_box", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:shulker_box", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:shulker_box", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:shulker_box", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:shulker_box", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:shulker_box", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:shulker_box", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:shulker_box", 9, 1, 43, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1b\x62\x6c\x6f\x63\x6b\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x73\x68\x75\x6c\x6b\x65\x72\x5f\x62\x6f\x78\x00"}, /* minecraft:item_name */
    {"minecraft:shulker_box", 10, 1, 22, "\x15\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x73\x68\x75\x6c\x6b\x65\x72\x5f\x62\x6f\x78"}, /* minecraft:item_model */
    {"minecraft:shulker_box", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:shulker_box", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:shulker_box", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:shulker_box", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:shulker_box", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:shulker_box", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:shulker_box", 77, 1, 1, "\x00"}, /* minecraft:container */
    {"minecraft:shulker_box", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:shulker_box", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:shulker_box", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:shulker_box", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:shulker_box", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:shulker_box", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:shulker_box", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:bundle", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:bundle", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:bundle", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:bundle", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:bundle", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:bundle", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:bundle", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:bundle", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:bundle", 9, 1, 37, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x15\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x62\x75\x6e\x64\x6c\x65\x00"}, /* minecraft:item_name */
    {"minecraft:bundle", 10, 1, 17, "\x10\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x62\x75\x6e\x64\x6c\x65"}, /* minecraft:item_model */
    {"minecraft:bundle", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:bundle", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:bundle", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:bundle", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:bundle", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:bundle", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:bundle", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:bundle", 52, 1, 1, "\x00"}, /* minecraft:bundle_contents */
    {"minecraft:bundle", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:bundle", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:bundle", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:bundle", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:bundle", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:bundle", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:lapis_lazuli", 1, 1, 1, "\x40"}, /* minecraft:max_stack_size */
    {"minecraft:lapis_lazuli", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:lapis_lazuli", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:lapis_lazuli", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:lapis_lazuli", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:lapis_lazuli", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:lapis_lazuli", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:lapis_lazuli", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:lapis_lazuli", 9, 1, 43, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1b\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x6c\x61\x70\x69\x73\x5f\x6c\x61\x7a\x75\x6c\x69\x00"}, /* minecraft:item_name */
    {"minecraft:lapis_lazuli", 10, 1, 23, "\x16\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x6c\x61\x70\x69\x73\x5f\x6c\x61\x7a\x75\x6c\x69"}, /* minecraft:item_model */
    {"minecraft:lapis_lazuli", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:lapis_lazuli", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:lapis_lazuli", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:lapis_lazuli", 64, 1, 1, "\x07"}, /* minecraft:provides_trim_material */
    {"minecraft:lapis_lazuli", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:lapis_lazuli", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:lapis_lazuli", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:lapis_lazuli", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:lapis_lazuli", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:lapis_lazuli", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:lapis_lazuli", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:lapis_lazuli", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:lapis_lazuli", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:lapis_lazuli", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:bucket", 1, 1, 1, "\x10"}, /* minecraft:max_stack_size */
    {"minecraft:bucket", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:bucket", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:bucket", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:bucket", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:bucket", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:bucket", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:bucket", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:bucket", 9, 1, 37, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x15\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x62\x75\x63\x6b\x65\x74\x00"}, /* minecraft:item_name */
    {"minecraft:bucket", 10, 1, 17, "\x10\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x62\x75\x63\x6b\x65\x74"}, /* minecraft:item_model */
    {"minecraft:bucket", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:bucket", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:bucket", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:bucket", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:bucket", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:bucket", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:bucket", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:bucket", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:bucket", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:bucket", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:bucket", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:bucket", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:bucket", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:bucket", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:coal", 1, 1, 1, "\x40"}, /* minecraft:max_stack_size */
    {"minecraft:coal", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:coal", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:coal", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:coal", 85, 1, 62, "\x00\x1b\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x74\x69\x6d\x65\x5f\x63\x6f\x61\x6c\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x73\x70\x65\x65\x64\x5f\x64\x65\x66\x61\x75\x6c\x74"}, /* minecraft:cooking_fuel */
    {"minecraft:coal", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:coal", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:coal", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:coal", 9, 1, 35, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x13\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x63\x6f\x61\x6c\x00"}, /* minecraft:item_name */
    {"minecraft:coal", 10, 1, 15, "\x0e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x61\x6c"}, /* minecraft:item_model */
    {"minecraft:coal", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:coal", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:coal", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:coal", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:coal", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:coal", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:coal", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:coal", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:coal", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:coal", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:coal", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:coal", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:coal", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:coal", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:blaze_powder", 1, 1, 1, "\x40"}, /* minecraft:max_stack_size */
    {"minecraft:blaze_powder", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:blaze_powder", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:blaze_powder", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:blaze_powder", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:blaze_powder", 86, 1, 65, "\x00\x1e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x62\x72\x65\x77\x69\x6e\x67\x2f\x75\x73\x65\x73\x5f\x64\x65\x66\x61\x75\x6c\x74\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x62\x72\x65\x77\x69\x6e\x67\x2f\x73\x70\x65\x65\x64\x5f\x64\x65\x66\x61\x75\x6c\x74"}, /* minecraft:brewing_fuel */
    {"minecraft:blaze_powder", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:blaze_powder", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:blaze_powder", 9, 1, 43, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1b\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x62\x6c\x61\x7a\x65\x5f\x70\x6f\x77\x64\x65\x72\x00"}, /* minecraft:item_name */
    {"minecraft:blaze_powder", 10, 1, 23, "\x16\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x62\x6c\x61\x7a\x65\x5f\x70\x6f\x77\x64\x65\x72"}, /* minecraft:item_model */
    {"minecraft:blaze_powder", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:blaze_powder", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:blaze_powder", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:blaze_powder", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:blaze_powder", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:blaze_powder", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:blaze_powder", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:blaze_powder", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:blaze_powder", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:blaze_powder", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:blaze_powder", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:blaze_powder", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:blaze_powder", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:blaze_powder", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:white_banner", 1, 1, 1, "\x10"}, /* minecraft:max_stack_size */
    {"minecraft:white_banner", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:white_banner", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:white_banner", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:white_banner", 85, 1, 69, "\x00\x22\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x74\x69\x6d\x65\x5f\x77\x6f\x6f\x64\x5f\x62\x6c\x6f\x63\x6b\x73\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x73\x70\x65\x65\x64\x5f\x64\x65\x66\x61\x75\x6c\x74"}, /* minecraft:cooking_fuel */
    {"minecraft:white_banner", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:white_banner", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:white_banner", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:white_banner", 9, 1, 44, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1c\x62\x6c\x6f\x63\x6b\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x77\x68\x69\x74\x65\x5f\x62\x61\x6e\x6e\x65\x72\x00"}, /* minecraft:item_name */
    {"minecraft:white_banner", 10, 1, 23, "\x16\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x77\x68\x69\x74\x65\x5f\x62\x61\x6e\x6e\x65\x72"}, /* minecraft:item_model */
    {"minecraft:white_banner", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:white_banner", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:white_banner", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:white_banner", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:white_banner", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:white_banner", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:white_banner", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:white_banner", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:white_banner", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:white_banner", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:white_banner", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:white_banner", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:white_banner", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:white_banner", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:music_disc_13", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:music_disc_13", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:music_disc_13", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:music_disc_13", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:music_disc_13", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:music_disc_13", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:music_disc_13", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:music_disc_13", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:music_disc_13", 9, 1, 44, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1c\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x6d\x75\x73\x69\x63\x5f\x64\x69\x73\x63\x5f\x31\x33\x00"}, /* minecraft:item_name */
    {"minecraft:music_disc_13", 10, 1, 24, "\x17\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x6d\x75\x73\x69\x63\x5f\x64\x69\x73\x63\x5f\x31\x33"}, /* minecraft:item_model */
    {"minecraft:music_disc_13", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:music_disc_13", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:music_disc_13", 66, 1, 1, "\x02"}, /* minecraft:jukebox_playable */
    {"minecraft:music_disc_13", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:music_disc_13", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:music_disc_13", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:music_disc_13", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:music_disc_13", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:music_disc_13", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:music_disc_13", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:music_disc_13", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:music_disc_13", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:music_disc_13", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:music_disc_13", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:wooden_spear", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:wooden_spear", 2, 1, 1, "\x3b"}, /* minecraft:max_damage */
    {"minecraft:wooden_spear", 3, 1, 1, "\x00"}, /* minecraft:damage */
    {"minecraft:wooden_spear", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:wooden_spear", 85, 1, 74, "\x00\x27\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x74\x69\x6d\x65\x5f\x77\x6f\x6f\x64\x5f\x69\x74\x65\x6d\x73\x5f\x6c\x61\x72\x67\x65\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x73\x70\x65\x65\x64\x5f\x64\x65\x66\x61\x75\x6c\x74"}, /* minecraft:cooking_fuel */
    {"minecraft:wooden_spear", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:wooden_spear", 31, 1, 1, "\x0f"}, /* minecraft:enchantable */
    {"minecraft:wooden_spear", 33, 1, 33, "\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x77\x6f\x6f\x64\x65\x6e\x5f\x74\x6f\x6f\x6c\x5f\x6d\x61\x74\x65\x72\x69\x61\x6c\x73"}, /* minecraft:repairable */
    {"minecraft:wooden_spear", 9, 1, 43, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1b\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x77\x6f\x6f\x64\x65\x6e\x5f\x73\x70\x65\x61\x72\x00"}, /* minecraft:item_name */
    {"minecraft:wooden_spear", 10, 1, 23, "\x16\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x77\x6f\x6f\x64\x65\x6e\x5f\x73\x70\x65\x61\x72"}, /* minecraft:item_model */
    {"minecraft:wooden_spear", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:wooden_spear", 8, 1, 1, "\x25"}, /* minecraft:damage_type */
    {"minecraft:wooden_spear", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:wooden_spear", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:wooden_spear", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:wooden_spear", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:wooden_spear", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:wooden_spear", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:wooden_spear", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:wooden_spear", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:wooden_spear", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:wooden_spear", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:wooden_spear", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:wooden_spear", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:iron_axe", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:iron_axe", 2, 1, 2, "\xfa\x01"}, /* minecraft:max_damage */
    {"minecraft:iron_axe", 3, 1, 1, "\x00"}, /* minecraft:damage */
    {"minecraft:iron_axe", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:iron_axe", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:iron_axe", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:iron_axe", 31, 1, 1, "\x0e"}, /* minecraft:enchantable */
    {"minecraft:iron_axe", 33, 1, 31, "\x00\x1d\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x69\x72\x6f\x6e\x5f\x74\x6f\x6f\x6c\x5f\x6d\x61\x74\x65\x72\x69\x61\x6c\x73"}, /* minecraft:repairable */
    {"minecraft:iron_axe", 9, 1, 39, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x17\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x69\x72\x6f\x6e\x5f\x61\x78\x65\x00"}, /* minecraft:item_name */
    {"minecraft:iron_axe", 10, 1, 19, "\x12\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x69\x72\x6f\x6e\x5f\x61\x78\x65"}, /* minecraft:item_model */
    {"minecraft:iron_axe", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:iron_axe", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:iron_axe", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:iron_axe", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:iron_axe", 43, 1, 1, "\x00"}, /* minecraft:block_transformer */
    {"minecraft:iron_axe", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:iron_axe", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:iron_axe", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:iron_axe", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:iron_axe", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:iron_axe", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:iron_axe", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:iron_axe", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:iron_axe", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:turtle_helmet", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:turtle_helmet", 2, 1, 2, "\x93\x02"}, /* minecraft:max_damage */
    {"minecraft:turtle_helmet", 3, 1, 1, "\x00"}, /* minecraft:damage */
    {"minecraft:turtle_helmet", 32, 1, 35, "\x04\x4d\x01\x16\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x74\x75\x72\x74\x6c\x65\x5f\x73\x63\x75\x74\x65\x00\x00\x01\x01\x01\x00\x00\xa8\x0b"}, /* minecraft:equippable */
    {"minecraft:turtle_helmet", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:turtle_helmet", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:turtle_helmet", 31, 1, 1, "\x09"}, /* minecraft:enchantable */
    {"minecraft:turtle_helmet", 33, 1, 33, "\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x72\x65\x70\x61\x69\x72\x73\x5f\x74\x75\x72\x74\x6c\x65\x5f\x68\x65\x6c\x6d\x65\x74"}, /* minecraft:repairable */
    {"minecraft:turtle_helmet", 9, 1, 44, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1c\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x74\x75\x72\x74\x6c\x65\x5f\x68\x65\x6c\x6d\x65\x74\x00"}, /* minecraft:item_name */
    {"minecraft:turtle_helmet", 10, 1, 24, "\x17\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x74\x75\x72\x74\x6c\x65\x5f\x68\x65\x6c\x6d\x65\x74"}, /* minecraft:item_model */
    {"minecraft:turtle_helmet", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:turtle_helmet", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:turtle_helmet", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:turtle_helmet", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:turtle_helmet", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:turtle_helmet", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:turtle_helmet", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:turtle_helmet", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:turtle_helmet", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:turtle_helmet", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:turtle_helmet", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:turtle_helmet", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:turtle_helmet", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:turtle_helmet", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:goat_horn", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:goat_horn", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:goat_horn", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:goat_horn", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:goat_horn", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:goat_horn", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:goat_horn", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:goat_horn", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:goat_horn", 9, 1, 40, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x18\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x67\x6f\x61\x74\x5f\x68\x6f\x72\x6e\x00"}, /* minecraft:item_name */
    {"minecraft:goat_horn", 10, 1, 20, "\x13\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x67\x6f\x61\x74\x5f\x68\x6f\x72\x6e"}, /* minecraft:item_model */
    {"minecraft:goat_horn", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:goat_horn", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:goat_horn", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:goat_horn", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:goat_horn", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:goat_horn", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:goat_horn", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:goat_horn", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:goat_horn", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:goat_horn", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:goat_horn", 63, 1, 1, "\x05"}, /* minecraft:instrument */
    {"minecraft:goat_horn", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:goat_horn", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:goat_horn", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:splash_potion", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:splash_potion", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:splash_potion", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:splash_potion", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:splash_potion", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:splash_potion", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:splash_potion", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:splash_potion", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:splash_potion", 9, 1, 44, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1c\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x73\x70\x6c\x61\x73\x68\x5f\x70\x6f\x74\x69\x6f\x6e\x00"}, /* minecraft:item_name */
    {"minecraft:splash_potion", 10, 1, 24, "\x17\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x73\x70\x6c\x61\x73\x68\x5f\x70\x6f\x74\x69\x6f\x6e"}, /* minecraft:item_model */
    {"minecraft:splash_potion", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:splash_potion", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:splash_potion", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:splash_potion", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:splash_potion", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:splash_potion", 53, 1, 4, "\x00\x00\x00\x00"}, /* minecraft:potion_contents */
    {"minecraft:splash_potion", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:splash_potion", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:splash_potion", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:splash_potion", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:splash_potion", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:splash_potion", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:splash_potion", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:splash_potion", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:crossbow", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:crossbow", 2, 1, 2, "\xd1\x03"}, /* minecraft:max_damage */
    {"minecraft:crossbow", 3, 1, 1, "\x00"}, /* minecraft:damage */
    {"minecraft:crossbow", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:crossbow", 85, 1, 74, "\x00\x27\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x74\x69\x6d\x65\x5f\x77\x6f\x6f\x64\x5f\x69\x74\x65\x6d\x73\x5f\x73\x6d\x61\x6c\x6c\x00\x1f\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x6f\x6f\x6b\x69\x6e\x67\x2f\x73\x70\x65\x65\x64\x5f\x64\x65\x66\x61\x75\x6c\x74"}, /* minecraft:cooking_fuel */
    {"minecraft:crossbow", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:crossbow", 31, 1, 1, "\x01"}, /* minecraft:enchantable */
    {"minecraft:crossbow", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:crossbow", 9, 1, 39, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x17\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x63\x72\x6f\x73\x73\x62\x6f\x77\x00"}, /* minecraft:item_name */
    {"minecraft:crossbow", 10, 1, 19, "\x12\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x63\x72\x6f\x73\x73\x62\x6f\x77"}, /* minecraft:item_model */
    {"minecraft:crossbow", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:crossbow", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:crossbow", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:crossbow", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:crossbow", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:crossbow", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:crossbow", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:crossbow", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:crossbow", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:crossbow", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:crossbow", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:crossbow", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:crossbow", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:crossbow", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:enchanted_book", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:enchanted_book", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:enchanted_book", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:enchanted_book", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:enchanted_book", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:enchanted_book", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:enchanted_book", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:enchanted_book", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:enchanted_book", 9, 1, 45, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1d\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x65\x6e\x63\x68\x61\x6e\x74\x65\x64\x5f\x62\x6f\x6f\x6b\x00"}, /* minecraft:item_name */
    {"minecraft:enchanted_book", 10, 1, 25, "\x18\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x65\x6e\x63\x68\x61\x6e\x74\x65\x64\x5f\x62\x6f\x6f\x6b"}, /* minecraft:item_model */
    {"minecraft:enchanted_book", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:enchanted_book", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:enchanted_book", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:enchanted_book", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:enchanted_book", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:enchanted_book", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:enchanted_book", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:enchanted_book", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:enchanted_book", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:enchanted_book", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:enchanted_book", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:enchanted_book", 45, 1, 1, "\x00"}, /* minecraft:stored_enchantments */
    {"minecraft:enchanted_book", 36, 0, 0, NULL}, /* minecraft:death_protection absent */
    {"minecraft:enchanted_book", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
    {"minecraft:totem_of_undying", 1, 1, 1, "\x01"}, /* minecraft:max_stack_size */
    {"minecraft:totem_of_undying", 2, 0, 0, NULL}, /* minecraft:max_damage absent */
    {"minecraft:totem_of_undying", 3, 0, 0, NULL}, /* minecraft:damage absent */
    {"minecraft:totem_of_undying", 32, 0, 0, NULL}, /* minecraft:equippable absent */
    {"minecraft:totem_of_undying", 85, 0, 0, NULL}, /* minecraft:cooking_fuel absent */
    {"minecraft:totem_of_undying", 86, 0, 0, NULL}, /* minecraft:brewing_fuel absent */
    {"minecraft:totem_of_undying", 31, 0, 0, NULL}, /* minecraft:enchantable absent */
    {"minecraft:totem_of_undying", 33, 0, 0, NULL}, /* minecraft:repairable absent */
    {"minecraft:totem_of_undying", 9, 1, 47, "\x0a\x08\x00\x09\x74\x72\x61\x6e\x73\x6c\x61\x74\x65\x00\x1f\x69\x74\x65\x6d\x2e\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x2e\x74\x6f\x74\x65\x6d\x5f\x6f\x66\x5f\x75\x6e\x64\x79\x69\x6e\x67\x00"}, /* minecraft:item_name */
    {"minecraft:totem_of_undying", 10, 1, 27, "\x1a\x6d\x69\x6e\x65\x63\x72\x61\x66\x74\x3a\x74\x6f\x74\x65\x6d\x5f\x6f\x66\x5f\x75\x6e\x64\x79\x69\x6e\x67"}, /* minecraft:item_model */
    {"minecraft:totem_of_undying", 34, 0, 0, NULL}, /* minecraft:glider absent */
    {"minecraft:totem_of_undying", 8, 0, 0, NULL}, /* minecraft:damage_type absent */
    {"minecraft:totem_of_undying", 66, 0, 0, NULL}, /* minecraft:jukebox_playable absent */
    {"minecraft:totem_of_undying", 64, 0, 0, NULL}, /* minecraft:provides_trim_material absent */
    {"minecraft:totem_of_undying", 43, 0, 0, NULL}, /* minecraft:block_transformer absent */
    {"minecraft:totem_of_undying", 53, 0, 0, NULL}, /* minecraft:potion_contents absent */
    {"minecraft:totem_of_undying", 77, 0, 0, NULL}, /* minecraft:container absent */
    {"minecraft:totem_of_undying", 52, 0, 0, NULL}, /* minecraft:bundle_contents absent */
    {"minecraft:totem_of_undying", 57, 0, 0, NULL}, /* minecraft:written_book_content absent */
    {"minecraft:totem_of_undying", 37, 0, 0, NULL}, /* minecraft:blocks_attacks absent */
    {"minecraft:totem_of_undying", 63, 0, 0, NULL}, /* minecraft:instrument absent */
    {"minecraft:totem_of_undying", 45, 0, 0, NULL}, /* minecraft:stored_enchantments absent */
    {"minecraft:totem_of_undying", 36, 1, 31, "\x02\x02\x00\x03\x09\x01\x84\x07\x00\x01\x01\x00\x15\x01\x64\x00\x01\x01\x00\x0b\x00\xa0\x06\x00\x01\x01\x00\x3f\x80\x00\x00"}, /* minecraft:death_protection */
    {"minecraft:totem_of_undying", 6, 0, 0, NULL}, /* minecraft:custom_name absent */
};

#define SAMPLE_ITEM_COUNT 1658
#define SAMPLE_COMPONENT_TYPE_COUNT 122
#define SAMPLE_DIGEST_ITEM_PROTOTYPES 0xC995F6C25F814520ULL
#define SAMPLE_DIGEST_ITEM_FACTS 0x8109089A71E7B39BULL /* block id, fits flag, feature count */
#define SAMPLE_DIGEST_COMPONENT_TYPES 0x0E6132C7180C950AULL

static const SampleRegistry sample_registries[] = {
    {"minecraft:attribute", 40, "minecraft:air_drag_modifier", "minecraft:waypoint_receive_range", 0x7E69AA2328DD8D1FULL},
    {"minecraft:block", 1286, "minecraft:air", "minecraft:firefly_bush", 0xEF9EA4AB491A9D5DULL},
    {"minecraft:block_entity_type", 49, "minecraft:furnace", "minecraft:potent_sulfur", 0xAF69C7DD7D508F38ULL},
    {"minecraft:consume_effect_type", 5, "minecraft:apply_effects", "minecraft:play_sound", 0x74133A3CCA1154C0ULL},
    {"minecraft:data_component_predicate_type", 15, "minecraft:damage", "minecraft:villager/variant", 0x0311AA9BD63BA999ULL},
    {"minecraft:data_component_type", 122, "minecraft:custom_data", "minecraft:cushion/color", 0xE413FB7789A82969ULL},
    {"minecraft:entity_type", 161, "minecraft:acacia_boat", "minecraft:fishing_bobber", 0xF1378D588A8ED68BULL},
    {"minecraft:item", 1658, "minecraft:air", "minecraft:ominous_bottle", 0xBA46B33355B4B2BAULL},
    {"minecraft:map_decoration_type", 40, "minecraft:player", "minecraft:ocean_ruin_warm", 0xE58349436B2D168DULL},
    {"minecraft:mob_effect", 40, "minecraft:speed", "minecraft:breath_of_the_nautilus", 0x2AAA31639988F675ULL},
    {"minecraft:potion", 46, "minecraft:water", "minecraft:infested", 0x7F595D44E52F59F5ULL},
    {"minecraft:sound_event", 1991, "minecraft:entity.allay.ambient_with_item", "minecraft:block.red_shrub.place", 0x384E749C1C32CB6CULL},
    {"minecraft:villager_profession", 15, "minecraft:none", "minecraft:weaponsmith", 0xE55215C41EE3C12BULL},
    {"minecraft:villager_type", 7, "minecraft:desert", "minecraft:taiga", 0x0750BC3421B99DE8ULL},
};

static const SampleEnchantment sample_enchantments[] = {
    {"minecraft:binding_curse", 1, 8, 1, "minecraft:enchantable/equippable", NULL, NULL, 0x100U},
    {"minecraft:density", 5, 2, 5, "minecraft:enchantable/mace", NULL, "minecraft:exclusive_set/damage", 0x002U},
    {"minecraft:lunge", 3, 2, 5, "minecraft:enchantable/lunge", NULL, NULL, 0x008U},
    {"minecraft:mending", 1, 4, 2, "minecraft:enchantable/durability", NULL, NULL, 0x001U},
    {"minecraft:protection", 4, 1, 10, "minecraft:enchantable/armor", NULL, "minecraft:exclusive_set/armor", 0x100U},
    {"minecraft:sharpness", 5, 1, 10, "minecraft:enchantable/sharp_weapon", "minecraft:enchantable/melee_weapon", "minecraft:exclusive_set/damage", 0x002U},
};
#define SAMPLE_ENCHANTMENT_COUNT 43
#define SAMPLE_DIGEST_ENCHANTMENTS 0x3677385E94C96AA4ULL

static const SampleLight sample_light[] = {
    {0, 0, 0, 4, {0,0,0,0,0,0}}, /* minecraft:air */
    {18650, 0, 0, 4, {0,0,0,0,0,0}}, /* minecraft:cave_air */
    {1, 0, 15, 1, {1,1,1,1,1,1}}, /* minecraft:stone */
    {4926, 14, 0, 4, {0,0,0,0,0,0}}, /* minecraft:torch */
    {4927, 14, 0, 4, {0,0,0,0,0,0}}, /* minecraft:wall_torch[facing=north] */
    {8686, 15, 15, 1, {1,1,1,1,1,1}}, /* minecraft:glowstone */
    {89, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:water[level=0] */
    {96, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:water[level=7] */
    {105, 15, 1, 0, {0,0,0,0,0,0}}, /* minecraft:lava[level=0] */
    {108, 15, 1, 0, {0,0,0,0,0,0}}, /* minecraft:lava[level=3] */
    {294, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:oak_leaves[distance=7,persistent=false,waterlogged=false] */
    {292, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:oak_leaves[distance=7,persistent=true,waterlogged=false] */
    {661, 0, 0, 4, {0,0,0,0,0,0}}, /* minecraft:glass */
    {30518, 0, 15, 0, {0,0,0,0,0,0}}, /* minecraft:tinted_glass */
    {8597, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:ice */
    {15252, 0, 0, 7, {1,0,2,2,2,2}}, /* minecraft:stone_slab[type=bottom,waterlogged=false] */
    {15250, 0, 0, 7, {0,1,2,2,2,2}}, /* minecraft:stone_slab[type=top,waterlogged=false] */
    {15254, 0, 15, 1, {1,1,1,1,1,1}}, /* minecraft:stone_slab[type=double,waterlogged=false] */
    {5474, 0, 0, 7, {1,2,1,2,2,2}}, /* minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false] */
    {5530, 0, 0, 7, {2,1,2,2,2,2}}, /* minecraft:oak_stairs[facing=east,half=top,shape=outer_left,waterlogged=false] */
    {8589, 0, 0, 7, {1,0,2,2,2,2}}, /* minecraft:snow[layers=1] */
    {8596, 0, 15, 3, {1,1,1,1,1,1}}, /* minecraft:snow[layers=8] */
    {16796, 0, 0, 7, {1,0,2,2,2,2}}, /* minecraft:dirt_path */
    {6875, 0, 0, 7, {1,0,2,2,2,2}}, /* minecraft:farmland[moisture=0] */
    {14739, 15, 15, 1, {1,1,1,1,1,1}}, /* minecraft:sea_lantern */
    {8693, 15, 15, 1, {1,1,1,1,1,1}}, /* minecraft:jack_o_lantern[facing=north] */
    {11213, 15, 15, 1, {1,1,1,1,1,1}}, /* minecraft:redstone_lamp[lit=true] */
    {11214, 0, 15, 1, {1,1,1,1,1,1}}, /* minecraft:redstone_lamp[lit=false] */
    {11722, 15, 1, 0, {0,0,0,0,0,0}}, /* minecraft:beacon */
    {8668, 0, 15, 1, {1,1,1,1,1,1}}, /* minecraft:soul_sand */
    {2362, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:cobweb */
    {14379, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:slime_block */
    {14381, 0, 0, 4, {0,0,0,0,0,0}}, /* minecraft:barrier[waterlogged=false] */
    {25173, 0, 1, 0, {0,0,0,0,0,0}}, /* minecraft:honey_block */
};

static const SampleOcclusion sample_occlusion[] = {
    {15252, 2, 15250, 3, 1}, /* minecraft:stone_slab[type=bottom,waterlogged=false] north | minecraft:stone_slab[type=top,waterlogged=false] south */
    {15252, 2, 15252, 3, 0}, /* minecraft:stone_slab[type=bottom,waterlogged=false] north | minecraft:stone_slab[type=bottom,waterlogged=false] south */
    {15250, 5, 15250, 4, 0}, /* minecraft:stone_slab[type=top,waterlogged=false] east | minecraft:stone_slab[type=top,waterlogged=false] west */
    {15252, 1, 15250, 0, 0}, /* minecraft:stone_slab[type=bottom,waterlogged=false] up | minecraft:stone_slab[type=top,waterlogged=false] down */
    {15252, 0, 0, 1, 1}, /* minecraft:stone_slab[type=bottom,waterlogged=false] down | minecraft:air up */
    {5474, 2, 0, 3, 1}, /* minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false] north | minecraft:air south */
    {5474, 3, 0, 2, 0}, /* minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false] south | minecraft:air north */
    {5474, 5, 5474, 4, 0}, /* minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false] east | minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false] west */
    {5474, 5, 15250, 4, 1}, /* minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false] east | minecraft:stone_slab[type=top,waterlogged=false] west */
    {5530, 0, 0, 1, 0}, /* minecraft:oak_stairs[facing=east,half=top,shape=outer_left,waterlogged=false] down | minecraft:air up */
    {5530, 2, 15252, 3, 1}, /* minecraft:oak_stairs[facing=east,half=top,shape=outer_left,waterlogged=false] north | minecraft:stone_slab[type=bottom,waterlogged=false] south */
    {5530, 1, 5474, 0, 1}, /* minecraft:oak_stairs[facing=east,half=top,shape=outer_left,waterlogged=false] up | minecraft:oak_stairs[facing=north,half=bottom,shape=straight,waterlogged=false] down */
    {8589, 0, 0, 1, 1}, /* minecraft:snow[layers=1] down | minecraft:air up */
    {8589, 2, 15250, 3, 0}, /* minecraft:snow[layers=1] north | minecraft:stone_slab[type=top,waterlogged=false] south */
    {8596, 1, 0, 0, 1}, /* minecraft:snow[layers=8] up | minecraft:air down */
    {16796, 1, 0, 0, 0}, /* minecraft:dirt_path up | minecraft:air down */
    {16796, 2, 15250, 3, 1}, /* minecraft:dirt_path north | minecraft:stone_slab[type=top,waterlogged=false] south */
    {1, 1, 0, 0, 1}, /* minecraft:stone up | minecraft:air down */
    {0, 1, 0, 0, 0}, /* minecraft:air up | minecraft:air down */
    {8668, 1, 0, 0, 1}, /* minecraft:soul_sand up | minecraft:air down */
};

#define SAMPLE_STATE_COUNT 35723
#define SAMPLE_DIGEST_LIGHT 0x2B9A9D55D14DA986ULL /* emission, dampening, flags, 6 face classes per state */
/* ---- END SAMPLES ---- */

/* FNV-1a 64, as PrintItemsLightSamples.Digest */
typedef struct {
    uint64_t hash;
} Digest;

static void digest_init(Digest *digest)
{
    digest->hash = 0xcbf29ce484222325ULL;
}

static void digest_byte(Digest *digest, uint32_t value)
{
    digest->hash ^= (uint64_t)(value & 0xFFU);
    digest->hash *= 0x100000001b3ULL;
}

static void digest_i32(Digest *digest, int32_t value)
{
    uint32_t bits = (uint32_t)value;
    int shift;

    for (shift = 0; shift < 32; shift += 8) digest_byte(digest, bits >> shift);
}

static void digest_bytes(Digest *digest, const unsigned char *data, size_t size)
{
    size_t index;

    for (index = 0; index < size; index++) digest_byte(digest, data[index]);
}

static void digest_str(Digest *digest, const char *text)
{
    digest_bytes(digest, (const unsigned char *)text, strlen(text));
    digest_byte(digest, 0U);
}

static int popcount32(uint32_t value)
{
    int count = 0;

    while (value != 0U) {
        count += (int)(value & 1U);
        value >>= 1;
    }
    return count;
}

/* ------------------------------------------------------------------ items */

static void item_sample_checks(void)
{
    size_t index;

    for (index = 0; index < sizeof(sample_items) / sizeof(sample_items[0]); index++) {
        const SampleItem *sample = &sample_items[index];
        const char *key = mc777_item_key(sample->id);

        check_at(key != NULL && strcmp(key, sample->key) == 0, "item key", sample->key);
        check_at(mc777_item_by_key(sample->key) == sample->id, "item id of key", sample->key);
        check_at(mc777_item_class(sample->id) == sample->item_class, "item class", sample->key);
        check_at(mc777_item_instance_of(sample->id, sample->item_class), "item instanceof its class", sample->key);
        check_at(mc777_item_instance_of(sample->id, MC777_ITEM_CLASS_ITEM), "item instanceof Item", sample->key);
        check_at(mc777_item_block(sample->id) == sample->block, "BlockItem.getBlock", sample->key);
        check_at(mc777_item_fits_inside_container_items(sample->id) == (sample->fits != 0), "canFitInsideContainerItems", sample->key);
        check_at(mc777_item_required_features(sample->id) == sample->features, "requiredFeatures", sample->key);
    }
    for (index = 0; index < sizeof(sample_components) / sizeof(sample_components[0]); index++) {
        const SampleComponent *sample = &sample_components[index];
        int32_t item_id = mc777_item_by_key(sample->item);
        McBytes value;
        bool present = mc777_item_prototype(item_id, sample->type, &value);

        check_at(present == (sample->present != 0), "prototype presence", sample->item);
        check_at(mc777_item_prototype(item_id, sample->type, NULL) == present, "prototype presence without value", sample->item);
        if (present && sample->present) {
            check_at(value.data != NULL && value.size == sample->size
                && memcmp(value.data, sample->bytes, sample->size) == 0, "prototype bytes", sample->item);
        } else {
            check_at(value.data == NULL && value.size == 0, "absent prototype leaves an empty value", sample->item);
        }
    }

    check(MC777_ITEM_ID_AIR == 0 && MC777_ITEM_ID_STONE == 1, "item id macros (air, stone)");
    check(MC777_ITEM_ID_SHIELD == mc777_item_by_key("minecraft:shield"), "MC777_ITEM_ID_SHIELD");
    check(MC777_ITEM_ID_BUCKET == mc777_item_by_key("minecraft:bucket"), "MC777_ITEM_ID_BUCKET");
    check(MC777_ITEM_ID_LAPIS_LAZULI == mc777_item_by_key("minecraft:lapis_lazuli"), "MC777_ITEM_ID_LAPIS_LAZULI");
    check(MC777_ITEM_ID_ENCHANTED_BOOK == mc777_item_by_key("minecraft:enchanted_book"), "MC777_ITEM_ID_ENCHANTED_BOOK");
    check(MC777_ITEM_ID_GLASS_PANE == mc777_item_by_key("minecraft:glass_pane"), "MC777_ITEM_ID_GLASS_PANE");
    check(MC777_ITEM_ID_OMINOUS_BOTTLE == MC777_GEN_INV_ITEM_COUNT - 1, "last item id macro");

    /* instanceof through the superclass chain */
    check(mc777_item_instance_of(mc777_item_by_key("minecraft:white_banner"), MC777_ITEM_CLASS_STANDING_AND_WALL_BLOCK_ITEM)
        && mc777_item_instance_of(mc777_item_by_key("minecraft:white_banner"), MC777_ITEM_CLASS_BLOCK_ITEM),
        "BannerItem extends StandingAndWallBlockItem extends BlockItem");
    check(mc777_item_instance_of(mc777_item_by_key("minecraft:splash_potion"), MC777_ITEM_CLASS_THROWABLE_POTION_ITEM)
        && mc777_item_instance_of(mc777_item_by_key("minecraft:splash_potion"), MC777_ITEM_CLASS_POTION_ITEM),
        "SplashPotionItem extends ThrowablePotionItem extends PotionItem");
    check(mc777_item_instance_of(mc777_item_by_key("minecraft:crossbow"), MC777_ITEM_CLASS_PROJECTILE_WEAPON_ITEM),
        "CrossbowItem extends ProjectileWeaponItem");
    check(!mc777_item_instance_of(mc777_item_by_key("minecraft:potion"), MC777_ITEM_CLASS_THROWABLE_POTION_ITEM),
        "PotionItem is no ThrowablePotionItem");
    check(!mc777_item_instance_of(mc777_item_by_key("minecraft:bundle"), MC777_ITEM_CLASS_BLOCK_ITEM),
        "BundleItem is no BlockItem");
    check(!mc777_item_instance_of(1, -1) && !mc777_item_instance_of(1, MC777_ITEM_CLASS_COUNT), "invalid class id");
}

static void item_range_checks(void)
{
    McBytes value;
    int32_t id;
    bool round_trip = true;

    check(mc777_item_key(-1) == NULL && mc777_item_key(MC777_GEN_INV_ITEM_COUNT) == NULL, "item key out of range");
    check(mc777_item_by_key(NULL) == -1 && mc777_item_by_key("") == -1, "item id of NULL and empty keys");
    check(mc777_item_by_key("minecraft:") == -1 && mc777_item_by_key("minecraft:no_such_item") == -1, "unknown item keys");
    check(mc777_item_by_key("stone") == 1 && mc777_item_by_key("air") == 0, "default minecraft namespace");
    check(mc777_item_by_key("other:stone") == -1 && mc777_item_by_key("minecraft:stone ") == -1, "keys match exactly");
    for (id = 0; id < MC777_GEN_INV_ITEM_COUNT; id++) {
        if (mc777_item_by_key(mc777_item_key(id)) != id) round_trip = false;
    }
    check(round_trip, "every item key maps back to its id");
    value.data = (const unsigned char *)"x";
    value.size = 1;
    check(!mc777_item_prototype(-1, MC777_DC_MAX_STACK_SIZE, &value) && value.data == NULL && value.size == 0,
        "prototype of an invalid item");
    check(!mc777_item_prototype(1, -1, &value) && !mc777_item_prototype(1, MC777_DC_TYPE_COUNT, &value),
        "prototype of an invalid type");
    check(mc777_item_required_features(-1) == 0U && mc777_item_class(-1) == -1 && mc777_item_block(-1) == -1
        && !mc777_item_fits_inside_container_items(MC777_GEN_INV_ITEM_COUNT), "item facts out of range");
}

static void item_digest_checks(void)
{
    Digest prototypes, facts, types;
    int32_t id, type;

    check(MC777_GEN_INV_ITEM_COUNT == SAMPLE_ITEM_COUNT, "item count");
    check(MC777_DC_TYPE_COUNT == SAMPLE_COMPONENT_TYPE_COUNT, "component type count");
    digest_init(&prototypes);
    digest_init(&facts);
    for (id = 0; id < MC777_GEN_INV_ITEM_COUNT; id++) {
        digest_str(&prototypes, mc777_item_key(id));
        for (type = 0; type < MC777_DC_TYPE_COUNT; type++) {
            McBytes value;

            if (mc777_item_prototype(id, type, &value)) {
                digest_i32(&prototypes, type);
                digest_i32(&prototypes, (int32_t)value.size);
                digest_bytes(&prototypes, value.data, value.size);
            }
        }
        digest_i32(&facts, mc777_item_block(id));
        digest_byte(&facts, mc777_item_fits_inside_container_items(id) ? 1U : 0U);
        digest_byte(&facts, (uint32_t)popcount32(mc777_item_required_features(id)));
    }
    check(prototypes.hash == SAMPLE_DIGEST_ITEM_PROTOTYPES, "every item prototype component (digest)");
    check(facts.hash == SAMPLE_DIGEST_ITEM_FACTS, "every item block, container fit and feature set (digest)");

    digest_init(&types);
    for (type = 0; type < MC777_DC_TYPE_COUNT; type++) {
        digest_str(&types, mc777_component_type_key(type));
        digest_byte(&types, mc777_component_type_transient(type) ? 1U : 0U);
    }
    check(types.hash == SAMPLE_DIGEST_COMPONENT_TYPES, "every component type key and transient flag (digest)");
    check(mc777_component_type_key(-1) == NULL && mc777_component_type_key(MC777_DC_TYPE_COUNT) == NULL,
        "component type key out of range");
    check(strcmp(mc777_component_type_key(MC777_DC_COOKING_FUEL), "minecraft:cooking_fuel") == 0
        && strcmp(mc777_component_type_key(MC777_DC_VILLAGER_VARIANT), "minecraft:villager/variant") == 0,
        "component type keys");
    check(mc777_component_type_transient(MC777_DC_CREATIVE_SLOT_LOCK) && mc777_component_type_transient(MC777_DC_ADDITIONAL_TRADE_COST)
        && mc777_component_type_transient(MC777_DC_MAP_POST_PROCESSING) && !mc777_component_type_transient(MC777_DC_DAMAGE)
        && !mc777_component_type_transient(-1), "transient component types");
}

/* ------------------------------------------------------------------ registries and enchantments */

static void registry_checks(void)
{
    size_t index;

    for (index = 0; index < sizeof(sample_registries) / sizeof(sample_registries[0]); index++) {
        const SampleRegistry *sample = &sample_registries[index];
        const char *first = mc777_static_registry_key(sample->name, 0);
        const char *last = mc777_static_registry_key(sample->name, sample->count - 1);
        Digest digest;
        int32_t id;
        bool all = true;

        check_at(first != NULL && strcmp(first, sample->first) == 0, "first registry key", sample->name);
        check_at(last != NULL && strcmp(last, sample->last) == 0, "last registry key", sample->name);
        check_at(mc777_static_registry_key(sample->name, sample->count) == NULL
            && mc777_static_registry_key(sample->name, -1) == NULL, "registry key out of range", sample->name);
        digest_init(&digest);
        for (id = 0; id < sample->count; id++) {
            const char *key = mc777_static_registry_key(sample->name, id);

            if (key == NULL) {
                all = false;
                break;
            }
            digest_str(&digest, key);
        }
        check_at(all && digest.hash == sample->digest, "every registry key (digest)", sample->name);
    }
    check(sizeof(mc777_gen_inv_registries) / sizeof(mc777_gen_inv_registries[0])
        == sizeof(sample_registries) / sizeof(sample_registries[0]), "static registry count");
    check(mc777_static_registry_key(NULL, 0) == NULL, "NULL registry");
    check(mc777_static_registry_key("minecraft:enchantment", 0) == NULL
        && mc777_static_registry_key("minecraft:damage_type", 0) == NULL, "dynamic registries are not static");
    check(mc777_static_registry_key("item", 1) != NULL && strcmp(mc777_static_registry_key("item", 1), "minecraft:stone") == 0,
        "registry name with the default namespace");
}

static void enchantment_checks(void)
{
    size_t index;
    Digest digest;
    int32_t entry;
    bool lookups = true;

    for (index = 0; index < sizeof(sample_enchantments) / sizeof(sample_enchantments[0]); index++) {
        const SampleEnchantment *sample = &sample_enchantments[index];
        const Mc777EnchantmentDef *def = mc777_enchantment_def(sample->key);

        check_at(def != NULL, "enchantment present", sample->key);
        if (def == NULL) continue;
        check_at(strcmp(def->key, sample->key) == 0 && def->max_level == sample->max_level
            && def->anvil_cost == sample->anvil_cost && def->weight == sample->weight && def->slots == sample->slots,
            "enchantment numbers", sample->key);
        check_at(strcmp(def->supported_items, sample->supported_items) == 0, "supported_items", sample->key);
        check_at(sample->primary_items == NULL ? def->primary_items == NULL
            : (def->primary_items != NULL && strcmp(def->primary_items, sample->primary_items) == 0), "primary_items", sample->key);
        check_at(sample->exclusive_set == NULL ? def->exclusive_set == NULL
            : (def->exclusive_set != NULL && strcmp(def->exclusive_set, sample->exclusive_set) == 0), "exclusive_set", sample->key);
    }
    check(MC777_GEN_INV_ENCHANTMENT_COUNT == SAMPLE_ENCHANTMENT_COUNT, "enchantment count");
    digest_init(&digest);
    for (entry = 0; entry < MC777_GEN_INV_ENCHANTMENT_COUNT; entry++) {
        const Mc777EnchantmentDef *def = &mc777_gen_inv_enchantments[entry];

        if (mc777_enchantment_def(def->key) != def) lookups = false;
        digest_str(&digest, def->key);
        digest_i32(&digest, def->max_level);
        digest_i32(&digest, def->anvil_cost);
        digest_i32(&digest, def->weight);
        digest_str(&digest, def->supported_items);
        digest_str(&digest, def->primary_items != NULL ? def->primary_items : "");
        digest_str(&digest, def->exclusive_set != NULL ? def->exclusive_set : "");
        digest_i32(&digest, (int32_t)def->slots);
    }
    check(lookups, "every enchantment is found by its key");
    check(digest.hash == SAMPLE_DIGEST_ENCHANTMENTS, "every enchantment definition (digest)");
    check(mc777_enchantment_def(NULL) == NULL && mc777_enchantment_def("minecraft:no_such_enchantment") == NULL,
        "unknown enchantments");
    check(mc777_enchantment_def("sharpness") == mc777_enchantment_def("minecraft:sharpness"), "enchantment default namespace");
}

/* ------------------------------------------------------------------ light */

static int face_class(uint16_t face)
{
    if (face == MC777_LIGHT_FACE_EMPTY) return 0;
    return mc777_light_faces_occlude(face, MC777_LIGHT_FACE_EMPTY) ? 1 : 2;
}

static unsigned light_flags(const Mc777BlockLight *light)
{
    return ((light->flags & MC777_LIGHT_FLAG_CAN_OCCLUDE) != 0U ? 1U : 0U)
        | ((light->flags & MC777_LIGHT_FLAG_USE_SHAPE) != 0U ? 2U : 0U)
        | ((light->flags & MC777_LIGHT_FLAG_SKYLIGHT_DOWN) != 0U ? 4U : 0U);
}

static void light_data_checks(void)
{
    size_t index;
    Digest digest;
    int32_t state;
    uint16_t a, b;
    bool symmetric = true, block_occludes = true;

    for (index = 0; index < sizeof(sample_light) / sizeof(sample_light[0]); index++) {
        const SampleLight *sample = &sample_light[index];
        const Mc777BlockLight *light = mc777_block_light(sample->state);
        char where[32];
        int direction;

        snprintf(where, sizeof(where), "state %d", (int)sample->state);
        check_at(light->emission == sample->emission && light->dampening == sample->dampening, "emission and dampening", where);
        check_at(light_flags(light) == sample->flags, "light flags", where);
        for (direction = 0; direction < 6; direction++) {
            check_at(face_class(light->face_shape[direction]) == sample->faces[direction], "face occlusion shape", where);
        }
    }
    for (index = 0; index < sizeof(sample_occlusion) / sizeof(sample_occlusion[0]); index++) {
        const SampleOcclusion *sample = &sample_occlusion[index];
        uint16_t face_a = mc777_block_light(sample->state_a)->face_shape[sample->direction_a];
        uint16_t face_b = mc777_block_light(sample->state_b)->face_shape[sample->direction_b];
        char where[48];

        snprintf(where, sizeof(where), "states %d/%d", (int)sample->state_a, (int)sample->state_b);
        check_at(mc777_light_faces_occlude(face_a, face_b) == (sample->occludes != 0), "Shapes.faceShapeOccludes", where);
    }

    check(MC777_GEN_LIGHT_STATE_COUNT == SAMPLE_STATE_COUNT && MC777_GEN_LIGHT_STATE_COUNT == MC777_BLOCK_STATE_COUNT,
        "block state count");
    digest_init(&digest);
    for (state = 0; state < MC777_GEN_LIGHT_STATE_COUNT; state++) {
        const Mc777BlockLight *light = mc777_block_light(state);
        int direction;

        digest_byte(&digest, light->emission);
        digest_byte(&digest, light->dampening);
        digest_byte(&digest, light_flags(light));
        for (direction = 0; direction < 6; direction++) {
            digest_byte(&digest, (uint32_t)face_class(light->face_shape[direction]));
        }
    }
    check(digest.hash == SAMPLE_DIGEST_LIGHT, "every block state light record (digest)");

    for (a = 0; a < MC777_GEN_LIGHT_FACE_COUNT; a++) {
        if (!mc777_light_faces_occlude(a, MC777_LIGHT_FACE_BLOCK)) block_occludes = false;
        for (b = 0; b < MC777_GEN_LIGHT_FACE_COUNT; b++) {
            if (mc777_light_faces_occlude(a, b) != mc777_light_faces_occlude(b, a)) symmetric = false;
        }
    }
    check(symmetric, "faceShapeOccludes is symmetric");
    check(block_occludes, "the full block face occludes every face");
    check(!mc777_light_faces_occlude(MC777_LIGHT_FACE_EMPTY, MC777_LIGHT_FACE_EMPTY), "empty faces do not occlude");
    check(!mc777_light_faces_occlude(MC777_GEN_LIGHT_FACE_COUNT, MC777_LIGHT_FACE_BLOCK)
        && !mc777_light_faces_occlude(MC777_LIGHT_FACE_BLOCK, 0xFFFFU), "unknown face ids");
    check(mc777_block_light(-1) == mc777_block_light(MC777_STATE_AIR)
        && mc777_block_light(MC777_BLOCK_STATE_COUNT) == mc777_block_light(MC777_STATE_AIR), "invalid states read as air");
}

int main(void)
{
    check(MC777_DC_TYPE_COUNT == 122, "122 data component types");
    check(MC777_DC_COOKING_FUEL == 85 && MC777_DC_BREWING_FUEL == 86, "26.3 fuel components");
    check(MC777_GEN_ITEM_COUNT == MC777_GEN_INV_ITEM_COUNT, "physics and inventory item tables agree");
    check(MC_MENU_STONECUTTER + 1 == MC777_MENU_TYPE_COUNT, "menu registry size");
    item_sample_checks();
    item_range_checks();
    item_digest_checks();
    registry_checks();
    enchantment_checks();
    light_data_checks();
    if (failures != 0) {
        fprintf(stderr, "medium itemdata: %d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("PASS medium itemdata (%d checks)\n", checks);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
