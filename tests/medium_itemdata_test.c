/* MEDIUM itemdata tests. Placeholder until the owning task (ITEMDATA)
 * fills it in; the slot contracts it starts from are checked here (see
 * docs/superpowers/plans/medium-inventory-slot-ownership.md).
 *
 * Slot under test: GENERATED-777-ITEMS (item keys and prototypes, component types, static registry keys, enchantment definitions).
 * The test includes api.c to reach the static internals and is not linked
 * with a second copy (Makefile), so it needs no shadow defines. */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium itemdata (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL medium itemdata: %s\n", what);
        failures++;
    }
}

int main(void)
{
    check(MC777_DC_TYPE_COUNT == 122,
        "122 data component types");
    check(MC777_DC_CUSTOM_DATA == 0 && MC777_DC_MAX_STACK_SIZE == 1,
        "first component ids");
    check(MC777_DC_COOKING_FUEL == 85 && MC777_DC_BREWING_FUEL == 86,
        "26.3 fuel components");
    check(MC777_DC_CUSHION_COLOR == MC777_DC_TYPE_COUNT - 1,
        "last component id");
    check(MC777_GEN_ITEM_COUNT == 1658,
        "item registry size");
    check(MC_MENU_STONECUTTER + 1 == MC777_MENU_TYPE_COUNT,
        "menu registry size");
    if (failures != 0) return 1;
    printf("PASS medium itemdata (placeholder, 6 contract checks)\n");
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
