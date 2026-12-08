/* MEDIUM menus tests. Placeholder until the owning task (MENUS-A and MENUS-B)
 * fills it in; the slot contracts it starts from are checked here (see
 * docs/superpowers/plans/medium-inventory-slot-ownership.md).
 *
 * Slot under test: MENUS-A and MENUS-B (AbstractContainerMenu, Slot, every menu type).
 * The test includes api.c to reach the static internals and is not linked
 * with a second copy (Makefile), so it needs no shadow defines. */
#include "api.c"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium menus (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL medium menus: %s\n", what);
        failures++;
    }
}

/* MENUS-A owns the menus_a_* functions (AbstractContainerMenu, storage
 * menus, InventoryMenu, furnaces, crafting, crafter). */
static void menus_a_checks(void)
{
    check(MC_INVENTORY_MENU_SIZE == MC777_INV_MENU_SIZE && MC_INVENTORY_MENU_SLOT_OFFHAND == MC777_INV_MENU_SLOT_OFFHAND,
        "InventoryMenu layout");
    check(MC_CONTAINER_INPUT_PICKUP == MC777_INPUT_PICKUP && MC_CONTAINER_INPUT_PICKUP_ALL == MC777_INPUT_PICKUP_ALL,
        "ContainerInput ids");
    check(MC_SLOT_CLICKED_OUTSIDE == MC777_SLOT_CLICKED_OUTSIDE,
        "outside click slot");
    check(MC777_MENU_MAX_SLOTS == 54 + 36 && MC777_MENU_CONTAINER_MAX == 54,
        "largest menu");
    check(MC_MENU_GENERIC_3X3 == 6, "dispenser/dropper menu registry id");
}

/* MENUS-B owns the menus_b_* functions (workstation menus). */
static void menus_b_checks(void)
{
    check(MC_MENU_MERCHANT == 19 && MC_MENU_STONECUTTER == 24,
        "workstation menu registry ids");
}

int main(void)
{
    menus_a_checks();
    menus_b_checks();
    if (failures != 0) return 1;
    printf("PASS medium menus (placeholder, 6 contract checks)\n");
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
