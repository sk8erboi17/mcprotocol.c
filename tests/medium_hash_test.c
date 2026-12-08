/* MEDIUM hash tests. Placeholder until the owning task (HASH)
 * fills it in; the slot contracts it starts from are checked here (see
 * docs/superpowers/plans/medium-inventory-slot-ownership.md).
 *
 * Slot under test: HASH (DataComponentPatch, component values, HashOps CRC32C, HashedStack).
 * The test includes api.c to reach the static internals and is not linked
 * with a second copy (Makefile), so it needs no shadow defines. */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium hash (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL medium hash: %s\n", what);
        failures++;
    }
}

int main(void)
{
    check(MC777_HASHED_PATCH_MAX == 256,
        "HashedPatchMap limit");
    check(MC777_CLICK_MAX_CHANGED_SLOTS == 128,
        "container_click changed slot limit");
    check(MC777_DC_CREATIVE_SLOT_LOCK == 20 && MC777_DC_ADDITIONAL_TRADE_COST == 42 && MC777_DC_MAP_POST_PROCESSING == 50,
        "transient component ids");
    if (failures != 0) return 1;
    printf("PASS medium hash (placeholder, 3 contract checks)\n");
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
