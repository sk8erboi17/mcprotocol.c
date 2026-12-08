/* MEDIUM gamemode tests. Placeholder until the owning task (GAMEMODE)
 * fills it in; the slot contracts it starts from are checked here (see
 * docs/superpowers/plans/medium-inventory-slot-ownership.md).
 *
 * Slot under test: GAMEMODE (MultiPlayerGameMode, screens, hand keys).
 * The test includes api.c to reach the static internals and is not linked
 * with a second copy (Makefile), so it needs no shadow defines. */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium gamemode (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL medium gamemode: %s\n", what);
        failures++;
    }
}

int main(void)
{
    check(MC_SWAP_BUTTON_OFFHAND == MC777_SWAP_BUTTON_OFFHAND && MC777_SWAP_BUTTON_OFFHAND == MC777_INV_SLOT_OFFHAND,
        "offhand swap button");
    check(MC777_PLAYER_ACTION_DROP_ALL_ITEMS == 4 && MC777_PLAYER_ACTION_SWAP_ITEM_WITH_OFFHAND == 7,
        "player_action ordinals");
    check(MC777_INV_SB_CONTAINER_CLICK == 18 && MC777_INV_SB_SET_CARRIED_ITEM == 54 && MC777_INV_SB_USE_ITEM == 67,
        "serverbound ids");
    if (failures != 0) return 1;
    printf("PASS medium gamemode (placeholder, 3 contract checks)\n");
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
