/* MEDIUM light tests. Placeholder until the owning task (LIGHT and LIGHTDATA)
 * fills it in; the slot contracts it starts from are checked here (see
 * docs/superpowers/plans/medium-inventory-slot-ownership.md).
 *
 * Slot under test: LIGHT and GENERATED-777-LIGHT (client light engine).
 * The test includes api.c to reach the static internals and is not linked
 * with a second copy (Makefile), so it needs no shadow defines. */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium light (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL medium light: %s\n", what);
        failures++;
    }
}

/* LIGHTDATA owns this function (GENERATED-777-LIGHT data checks). */
static void light_data_checks(void)
{
    check(MC777_LIGHT_FACE_EMPTY == 0U && MC777_LIGHT_FACE_BLOCK == 1U,
        "face shape ids");
    check(sizeof(((Mc777BlockLight *)0)->face_shape) / sizeof(uint16_t) == 6U,
        "one face shape per Direction");
}

/* LIGHT owns the rest of this file (light engine checks). */
static void light_engine_checks(void)
{
    check(MC777_INV_CB_LEVEL_CHUNK_WITH_LIGHT == 46 && MC777_INV_CB_LIGHT_UPDATE == 49 && MC777_INV_CB_FORGET_LEVEL_CHUNK == 38,
        "light packet ids");
}

int main(void)
{
    light_data_checks();
    light_engine_checks();
    if (failures != 0) return 1;
    printf("PASS medium light (placeholder, 3 contract checks)\n");
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
