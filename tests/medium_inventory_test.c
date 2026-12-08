/* MEDIUM inventory tests. Placeholder until the owning task (INVENTORY)
 * fills it in; the slot contracts it starts from are checked here (see
 * docs/superpowers/plans/medium-inventory-slot-ownership.md).
 *
 * Slot under test: INVENTORY (ItemStack, Inventory, McInventory, clientbound packets).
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

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL medium inventory: %s\n", what);
        failures++;
    }
}

int main(void)
{
    check(MC_INVENTORY_SIZE == MC777_INV_SIZE && MC_INVENTORY_MAIN_SIZE == MC777_INV_MAIN_SIZE,
        "inventory sizes");
    check(MC_INVENTORY_SLOT_FEET == MC777_INV_SLOT_FEET && MC_INVENTORY_SLOT_HEAD == MC777_INV_SLOT_HEAD,
        "armor slots");
    check(MC_INVENTORY_SLOT_OFFHAND == MC777_INV_SLOT_OFFHAND && MC_INVENTORY_SLOT_SADDLE == MC777_INV_SLOT_SADDLE,
        "offhand and saddle slots");
    check(MC777_INV_CB_CONTAINER_SET_SLOT == 20 && MC777_INV_CB_SET_PLAYER_INVENTORY == 110 && MC777_INV_CFG_UPDATE_TAGS == 14,
        "clientbound ids");
    if (failures != 0) return 1;
    printf("PASS medium inventory (placeholder, 4 contract checks)\n");
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
