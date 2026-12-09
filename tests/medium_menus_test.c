/* MEDIUM menus tests: the MENUS-A menus (AbstractContainerMenu, Slot, the
 * storage menus, InventoryMenu, crafting, crafter, furnaces, brewing stand,
 * beacon, mount menus) against Mojang's 26.3 menu classes: menu layouts,
 * containers, data slots, BundleContents' Fraction arithmetic and the click
 * scenarios below. The workstation menus (MENUS-B) have their own test,
 * tests/medium_menus_b_test.c.
 *
 * Slot under test: MENUS-A (AbstractContainerMenu, Slot, the A menu types).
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
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition) {
        fprintf(stderr, "FAIL medium menus: %s\n", what);
        failures++;
    }
}

/* ---- MENUS-A (AbstractContainerMenu, Slot, storage menus) ----
 *
 * Every expected value below was produced by running the 26.3 client menu
 * classes (ChestMenu, InventoryMenu, CraftingMenu, CrafterMenu, the
 * furnaces, BrewingStandMenu, BeaconMenu, HorseInventoryMenu, ...) on a
 * Player with these items: the layouts, the Fraction values and, for each
 * scenario, the slots after the clicks (AbstractContainerMenu.clicked or
 * CrafterMenu.setSlotState). The scenarios need the INVENTORY, HASH,
 * ITEMDATA and MATH slots; while those are stubs they print SKIP, and
 * MC_MENUS_REQUIRE_INVENTORY=1 turns that SKIP into a failure. */

typedef struct {
    int32_t slot;                    /* menu slot, -1 carried, 1000 + i Inventory slot i */
    int32_t item;
    int32_t count;
    const char *patch;               /* DataComponentPatch stream bytes, hex ("" empty) */
} MenusAStack;

typedef struct {
    int32_t slot, button, input;     /* input -2: CrafterMenu.setSlotState(slot, button != 0) */
} MenusAClick;

typedef struct {
    const char *name;
    int32_t menu_type;
    int32_t columns;                 /* mount menus */
    bool creative;
    const MenusAStack *setup;
    size_t setup_count;
    const MenusAClick *clicks;
    size_t click_count;
    const MenusAStack *expected;     /* every non-empty slot afterwards */
    size_t expected_count;
} MenusAScenario;

typedef struct {
    uint8_t kind;                    /* Mc777SlotKind */
    int16_t index;                   /* Slot.getContainerSlot() */
    bool player;                     /* Slot.container is the player Inventory */
} MenusALayoutSlot;

typedef struct {
    int32_t menu_type;
    int32_t columns;
    int32_t data_count;
    const MenusALayoutSlot *slots;
    int32_t slot_count;
} MenusALayout;

/* ---- BEGIN GENERATED: tools/unit_oracle/menus_a/run.sh (MenusAOracle, Mojang 26.3 menu classes) ---- */
#define MENUS_A_BINDING_CURSE_ID 2
static const int32_t menus_a_tag_beacon_payment_items[] = {1023, 1013, 1012, 1022, 1018};
static const int32_t menus_a_tag_brewing_potion_inputs[] = {1271, 1442, 1445, 1270};
static const int32_t menus_a_set_furnace[] = {1017, 95};
static const int32_t menus_a_set_blast_furnace[] = {1017};
static const int32_t menus_a_set_smoker[] = {1260};
static const int32_t menus_a_set_brewing_input[] = {1271};
static const int32_t menus_a_set_brewing_reagent[] = {1269, 1274, 824};
static const MenusALayoutSlot menus_a_layout0[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout1[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, false},
    {MC777_SLOT_KIND_PLAIN, 10, false},
    {MC777_SLOT_KIND_PLAIN, 11, false},
    {MC777_SLOT_KIND_PLAIN, 12, false},
    {MC777_SLOT_KIND_PLAIN, 13, false},
    {MC777_SLOT_KIND_PLAIN, 14, false},
    {MC777_SLOT_KIND_PLAIN, 15, false},
    {MC777_SLOT_KIND_PLAIN, 16, false},
    {MC777_SLOT_KIND_PLAIN, 17, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout2[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, false},
    {MC777_SLOT_KIND_PLAIN, 10, false},
    {MC777_SLOT_KIND_PLAIN, 11, false},
    {MC777_SLOT_KIND_PLAIN, 12, false},
    {MC777_SLOT_KIND_PLAIN, 13, false},
    {MC777_SLOT_KIND_PLAIN, 14, false},
    {MC777_SLOT_KIND_PLAIN, 15, false},
    {MC777_SLOT_KIND_PLAIN, 16, false},
    {MC777_SLOT_KIND_PLAIN, 17, false},
    {MC777_SLOT_KIND_PLAIN, 18, false},
    {MC777_SLOT_KIND_PLAIN, 19, false},
    {MC777_SLOT_KIND_PLAIN, 20, false},
    {MC777_SLOT_KIND_PLAIN, 21, false},
    {MC777_SLOT_KIND_PLAIN, 22, false},
    {MC777_SLOT_KIND_PLAIN, 23, false},
    {MC777_SLOT_KIND_PLAIN, 24, false},
    {MC777_SLOT_KIND_PLAIN, 25, false},
    {MC777_SLOT_KIND_PLAIN, 26, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout3[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, false},
    {MC777_SLOT_KIND_PLAIN, 10, false},
    {MC777_SLOT_KIND_PLAIN, 11, false},
    {MC777_SLOT_KIND_PLAIN, 12, false},
    {MC777_SLOT_KIND_PLAIN, 13, false},
    {MC777_SLOT_KIND_PLAIN, 14, false},
    {MC777_SLOT_KIND_PLAIN, 15, false},
    {MC777_SLOT_KIND_PLAIN, 16, false},
    {MC777_SLOT_KIND_PLAIN, 17, false},
    {MC777_SLOT_KIND_PLAIN, 18, false},
    {MC777_SLOT_KIND_PLAIN, 19, false},
    {MC777_SLOT_KIND_PLAIN, 20, false},
    {MC777_SLOT_KIND_PLAIN, 21, false},
    {MC777_SLOT_KIND_PLAIN, 22, false},
    {MC777_SLOT_KIND_PLAIN, 23, false},
    {MC777_SLOT_KIND_PLAIN, 24, false},
    {MC777_SLOT_KIND_PLAIN, 25, false},
    {MC777_SLOT_KIND_PLAIN, 26, false},
    {MC777_SLOT_KIND_PLAIN, 27, false},
    {MC777_SLOT_KIND_PLAIN, 28, false},
    {MC777_SLOT_KIND_PLAIN, 29, false},
    {MC777_SLOT_KIND_PLAIN, 30, false},
    {MC777_SLOT_KIND_PLAIN, 31, false},
    {MC777_SLOT_KIND_PLAIN, 32, false},
    {MC777_SLOT_KIND_PLAIN, 33, false},
    {MC777_SLOT_KIND_PLAIN, 34, false},
    {MC777_SLOT_KIND_PLAIN, 35, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout4[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, false},
    {MC777_SLOT_KIND_PLAIN, 10, false},
    {MC777_SLOT_KIND_PLAIN, 11, false},
    {MC777_SLOT_KIND_PLAIN, 12, false},
    {MC777_SLOT_KIND_PLAIN, 13, false},
    {MC777_SLOT_KIND_PLAIN, 14, false},
    {MC777_SLOT_KIND_PLAIN, 15, false},
    {MC777_SLOT_KIND_PLAIN, 16, false},
    {MC777_SLOT_KIND_PLAIN, 17, false},
    {MC777_SLOT_KIND_PLAIN, 18, false},
    {MC777_SLOT_KIND_PLAIN, 19, false},
    {MC777_SLOT_KIND_PLAIN, 20, false},
    {MC777_SLOT_KIND_PLAIN, 21, false},
    {MC777_SLOT_KIND_PLAIN, 22, false},
    {MC777_SLOT_KIND_PLAIN, 23, false},
    {MC777_SLOT_KIND_PLAIN, 24, false},
    {MC777_SLOT_KIND_PLAIN, 25, false},
    {MC777_SLOT_KIND_PLAIN, 26, false},
    {MC777_SLOT_KIND_PLAIN, 27, false},
    {MC777_SLOT_KIND_PLAIN, 28, false},
    {MC777_SLOT_KIND_PLAIN, 29, false},
    {MC777_SLOT_KIND_PLAIN, 30, false},
    {MC777_SLOT_KIND_PLAIN, 31, false},
    {MC777_SLOT_KIND_PLAIN, 32, false},
    {MC777_SLOT_KIND_PLAIN, 33, false},
    {MC777_SLOT_KIND_PLAIN, 34, false},
    {MC777_SLOT_KIND_PLAIN, 35, false},
    {MC777_SLOT_KIND_PLAIN, 36, false},
    {MC777_SLOT_KIND_PLAIN, 37, false},
    {MC777_SLOT_KIND_PLAIN, 38, false},
    {MC777_SLOT_KIND_PLAIN, 39, false},
    {MC777_SLOT_KIND_PLAIN, 40, false},
    {MC777_SLOT_KIND_PLAIN, 41, false},
    {MC777_SLOT_KIND_PLAIN, 42, false},
    {MC777_SLOT_KIND_PLAIN, 43, false},
    {MC777_SLOT_KIND_PLAIN, 44, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout5[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, false},
    {MC777_SLOT_KIND_PLAIN, 10, false},
    {MC777_SLOT_KIND_PLAIN, 11, false},
    {MC777_SLOT_KIND_PLAIN, 12, false},
    {MC777_SLOT_KIND_PLAIN, 13, false},
    {MC777_SLOT_KIND_PLAIN, 14, false},
    {MC777_SLOT_KIND_PLAIN, 15, false},
    {MC777_SLOT_KIND_PLAIN, 16, false},
    {MC777_SLOT_KIND_PLAIN, 17, false},
    {MC777_SLOT_KIND_PLAIN, 18, false},
    {MC777_SLOT_KIND_PLAIN, 19, false},
    {MC777_SLOT_KIND_PLAIN, 20, false},
    {MC777_SLOT_KIND_PLAIN, 21, false},
    {MC777_SLOT_KIND_PLAIN, 22, false},
    {MC777_SLOT_KIND_PLAIN, 23, false},
    {MC777_SLOT_KIND_PLAIN, 24, false},
    {MC777_SLOT_KIND_PLAIN, 25, false},
    {MC777_SLOT_KIND_PLAIN, 26, false},
    {MC777_SLOT_KIND_PLAIN, 27, false},
    {MC777_SLOT_KIND_PLAIN, 28, false},
    {MC777_SLOT_KIND_PLAIN, 29, false},
    {MC777_SLOT_KIND_PLAIN, 30, false},
    {MC777_SLOT_KIND_PLAIN, 31, false},
    {MC777_SLOT_KIND_PLAIN, 32, false},
    {MC777_SLOT_KIND_PLAIN, 33, false},
    {MC777_SLOT_KIND_PLAIN, 34, false},
    {MC777_SLOT_KIND_PLAIN, 35, false},
    {MC777_SLOT_KIND_PLAIN, 36, false},
    {MC777_SLOT_KIND_PLAIN, 37, false},
    {MC777_SLOT_KIND_PLAIN, 38, false},
    {MC777_SLOT_KIND_PLAIN, 39, false},
    {MC777_SLOT_KIND_PLAIN, 40, false},
    {MC777_SLOT_KIND_PLAIN, 41, false},
    {MC777_SLOT_KIND_PLAIN, 42, false},
    {MC777_SLOT_KIND_PLAIN, 43, false},
    {MC777_SLOT_KIND_PLAIN, 44, false},
    {MC777_SLOT_KIND_PLAIN, 45, false},
    {MC777_SLOT_KIND_PLAIN, 46, false},
    {MC777_SLOT_KIND_PLAIN, 47, false},
    {MC777_SLOT_KIND_PLAIN, 48, false},
    {MC777_SLOT_KIND_PLAIN, 49, false},
    {MC777_SLOT_KIND_PLAIN, 50, false},
    {MC777_SLOT_KIND_PLAIN, 51, false},
    {MC777_SLOT_KIND_PLAIN, 52, false},
    {MC777_SLOT_KIND_PLAIN, 53, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout6[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout7[] = {
    {MC777_SLOT_KIND_CRAFTER, 0, false},
    {MC777_SLOT_KIND_CRAFTER, 1, false},
    {MC777_SLOT_KIND_CRAFTER, 2, false},
    {MC777_SLOT_KIND_CRAFTER, 3, false},
    {MC777_SLOT_KIND_CRAFTER, 4, false},
    {MC777_SLOT_KIND_CRAFTER, 5, false},
    {MC777_SLOT_KIND_CRAFTER, 6, false},
    {MC777_SLOT_KIND_CRAFTER, 7, false},
    {MC777_SLOT_KIND_CRAFTER, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
    {MC777_SLOT_KIND_NON_INTERACTIVE_RESULT, 0, false},
};
static const MenusALayoutSlot menus_a_layout8[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout9[] = {
    {MC777_SLOT_KIND_SHULKER_BOX, 0, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 1, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 2, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 3, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 4, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 5, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 6, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 7, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 8, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 9, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 10, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 11, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 12, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 13, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 14, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 15, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 16, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 17, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 18, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 19, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 20, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 21, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 22, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 23, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 24, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 25, false},
    {MC777_SLOT_KIND_SHULKER_BOX, 26, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout10[] = {
    {MC777_SLOT_KIND_RESULT, 0, false},
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout11[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_FURNACE_FUEL, 1, false},
    {MC777_SLOT_KIND_FURNACE_RESULT, 2, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout12[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_FURNACE_FUEL, 1, false},
    {MC777_SLOT_KIND_FURNACE_RESULT, 2, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout13[] = {
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_FURNACE_FUEL, 1, false},
    {MC777_SLOT_KIND_FURNACE_RESULT, 2, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout14[] = {
    {MC777_SLOT_KIND_BREWING_POTION, 0, false},
    {MC777_SLOT_KIND_BREWING_POTION, 1, false},
    {MC777_SLOT_KIND_BREWING_POTION, 2, false},
    {MC777_SLOT_KIND_BREWING_INGREDIENT, 3, false},
    {MC777_SLOT_KIND_BREWING_FUEL, 4, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout15[] = {
    {MC777_SLOT_KIND_BEACON_PAYMENT, 0, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout16[] = {
    {MC777_SLOT_KIND_RESULT, 0, false},
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_ARMOR, 39, true},
    {MC777_SLOT_KIND_ARMOR, 38, true},
    {MC777_SLOT_KIND_ARMOR, 37, true},
    {MC777_SLOT_KIND_ARMOR, 36, true},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
    {MC777_SLOT_KIND_OFFHAND, 40, true},
};
static const MenusALayoutSlot menus_a_layout17[] = {
    {MC777_SLOT_KIND_ARMOR, 0, false},
    {MC777_SLOT_KIND_ARMOR, 0, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayoutSlot menus_a_layout18[] = {
    {MC777_SLOT_KIND_ARMOR, 0, false},
    {MC777_SLOT_KIND_ARMOR, 0, false},
    {MC777_SLOT_KIND_PLAIN, 0, false},
    {MC777_SLOT_KIND_PLAIN, 1, false},
    {MC777_SLOT_KIND_PLAIN, 2, false},
    {MC777_SLOT_KIND_PLAIN, 3, false},
    {MC777_SLOT_KIND_PLAIN, 4, false},
    {MC777_SLOT_KIND_PLAIN, 5, false},
    {MC777_SLOT_KIND_PLAIN, 6, false},
    {MC777_SLOT_KIND_PLAIN, 7, false},
    {MC777_SLOT_KIND_PLAIN, 8, false},
    {MC777_SLOT_KIND_PLAIN, 9, false},
    {MC777_SLOT_KIND_PLAIN, 10, false},
    {MC777_SLOT_KIND_PLAIN, 11, false},
    {MC777_SLOT_KIND_PLAIN, 12, false},
    {MC777_SLOT_KIND_PLAIN, 13, false},
    {MC777_SLOT_KIND_PLAIN, 14, false},
    {MC777_SLOT_KIND_PLAIN, 9, true},
    {MC777_SLOT_KIND_PLAIN, 10, true},
    {MC777_SLOT_KIND_PLAIN, 11, true},
    {MC777_SLOT_KIND_PLAIN, 12, true},
    {MC777_SLOT_KIND_PLAIN, 13, true},
    {MC777_SLOT_KIND_PLAIN, 14, true},
    {MC777_SLOT_KIND_PLAIN, 15, true},
    {MC777_SLOT_KIND_PLAIN, 16, true},
    {MC777_SLOT_KIND_PLAIN, 17, true},
    {MC777_SLOT_KIND_PLAIN, 18, true},
    {MC777_SLOT_KIND_PLAIN, 19, true},
    {MC777_SLOT_KIND_PLAIN, 20, true},
    {MC777_SLOT_KIND_PLAIN, 21, true},
    {MC777_SLOT_KIND_PLAIN, 22, true},
    {MC777_SLOT_KIND_PLAIN, 23, true},
    {MC777_SLOT_KIND_PLAIN, 24, true},
    {MC777_SLOT_KIND_PLAIN, 25, true},
    {MC777_SLOT_KIND_PLAIN, 26, true},
    {MC777_SLOT_KIND_PLAIN, 27, true},
    {MC777_SLOT_KIND_PLAIN, 28, true},
    {MC777_SLOT_KIND_PLAIN, 29, true},
    {MC777_SLOT_KIND_PLAIN, 30, true},
    {MC777_SLOT_KIND_PLAIN, 31, true},
    {MC777_SLOT_KIND_PLAIN, 32, true},
    {MC777_SLOT_KIND_PLAIN, 33, true},
    {MC777_SLOT_KIND_PLAIN, 34, true},
    {MC777_SLOT_KIND_PLAIN, 35, true},
    {MC777_SLOT_KIND_PLAIN, 0, true},
    {MC777_SLOT_KIND_PLAIN, 1, true},
    {MC777_SLOT_KIND_PLAIN, 2, true},
    {MC777_SLOT_KIND_PLAIN, 3, true},
    {MC777_SLOT_KIND_PLAIN, 4, true},
    {MC777_SLOT_KIND_PLAIN, 5, true},
    {MC777_SLOT_KIND_PLAIN, 6, true},
    {MC777_SLOT_KIND_PLAIN, 7, true},
    {MC777_SLOT_KIND_PLAIN, 8, true},
};
static const MenusALayout menus_a_layouts[] = {
    {MC_MENU_GENERIC_9X1, 0, 0, menus_a_layout0, 45},
    {MC_MENU_GENERIC_9X2, 0, 0, menus_a_layout1, 54},
    {MC_MENU_GENERIC_9X3, 0, 0, menus_a_layout2, 63},
    {MC_MENU_GENERIC_9X4, 0, 0, menus_a_layout3, 72},
    {MC_MENU_GENERIC_9X5, 0, 0, menus_a_layout4, 81},
    {MC_MENU_GENERIC_9X6, 0, 0, menus_a_layout5, 90},
    {MC_MENU_GENERIC_3X3, 0, 0, menus_a_layout6, 45},
    {MC_MENU_CRAFTER_3X3, 0, 10, menus_a_layout7, 46},
    {MC_MENU_HOPPER, 0, 0, menus_a_layout8, 41},
    {MC_MENU_SHULKER_BOX, 0, 0, menus_a_layout9, 63},
    {MC_MENU_CRAFTING, 0, 0, menus_a_layout10, 46},
    {MC_MENU_FURNACE, 0, 4, menus_a_layout11, 39},
    {MC_MENU_BLAST_FURNACE, 0, 4, menus_a_layout12, 39},
    {MC_MENU_SMOKER, 0, 4, menus_a_layout13, 39},
    {MC_MENU_BREWING_STAND, 0, 4, menus_a_layout14, 41},
    {MC_MENU_BEACON, 0, 3, menus_a_layout15, 37},
    {MC_MENU_INVENTORY, 0, 0, menus_a_layout16, 46},
    {MC_MENU_HORSE, 0, 0, menus_a_layout17, 38},
    {MC_MENU_HORSE, 5, 0, menus_a_layout18, 53},
};
static const int32_t menus_a_fractions[][2] = {{1, 64}, {5, 32}, {5, 64}, {163, 6336}, {1, 16}, {60, 1}, {4, 15}, {1, 2}, {7, 6}};
#define MENUS_A_FRACTION_OVERFLOWS 1
/* chest pickup left */
static const MenusAStack menus_a_s0_setup[] = {
    {0, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s0_clicks[] = {
    {0, 0, 0},
};
static const MenusAStack menus_a_s0_expected[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
/* chest pickup right odd */
static const MenusAStack menus_a_s1_setup[] = {
    {0, 1, 9, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s1_clicks[] = {
    {0, 1, 0},
};
static const MenusAStack menus_a_s1_expected[] = {
    {0, 1, 4, ""}, /* minecraft:stone */
    {-1, 1, 5, ""}, /* minecraft:stone */
};
/* chest place all */
static const MenusAStack menus_a_s2_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s2_clicks[] = {
    {3, 0, 0},
};
static const MenusAStack menus_a_s2_expected[] = {
    {3, 1, 10, ""}, /* minecraft:stone */
};
/* chest place one */
static const MenusAStack menus_a_s3_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s3_clicks[] = {
    {3, 1, 0}, {3, 1, 0},
};
static const MenusAStack menus_a_s3_expected[] = {
    {3, 1, 2, ""}, /* minecraft:stone */
    {-1, 1, 8, ""}, /* minecraft:stone */
};
/* chest merge capped */
static const MenusAStack menus_a_s4_setup[] = {
    {4, 1, 60, ""}, /* minecraft:stone */
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s4_clicks[] = {
    {4, 0, 0},
};
static const MenusAStack menus_a_s4_expected[] = {
    {4, 1, 64, ""}, /* minecraft:stone */
    {-1, 1, 6, ""}, /* minecraft:stone */
};
/* chest swap different */
static const MenusAStack menus_a_s5_setup[] = {
    {5, 1012, 3, ""}, /* minecraft:diamond */
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s5_clicks[] = {
    {5, 0, 0},
};
static const MenusAStack menus_a_s5_expected[] = {
    {5, 1, 10, ""}, /* minecraft:stone */
    {-1, 1012, 3, ""}, /* minecraft:diamond */
};
/* chest full same item */
static const MenusAStack menus_a_s6_setup[] = {
    {5, 1, 64, ""}, /* minecraft:stone */
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s6_clicks[] = {
    {5, 1, 0},
};
static const MenusAStack menus_a_s6_expected[] = {
    {5, 1, 64, ""}, /* minecraft:stone */
    {-1, 1, 10, ""}, /* minecraft:stone */
};
/* chest swap over max */
static const MenusAStack menus_a_s7_setup[] = {
    {6, 1012, 3, ""}, /* minecraft:diamond */
    {-1, 1265, 40, ""}, /* minecraft:ender_pearl */
};
static const MenusAClick menus_a_s7_clicks[] = {
    {6, 0, 0},
};
static const MenusAStack menus_a_s7_expected[] = {
    {6, 1012, 3, ""}, /* minecraft:diamond */
    {-1, 1265, 40, ""}, /* minecraft:ender_pearl */
};
/* chest outside */
static const MenusAStack menus_a_s8_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s8_clicks[] = {
    {-999, 1, 0}, {-999, 1, 0}, {-999, 0, 0},
};
/* chest negative slot */
static const MenusAStack menus_a_s9_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
    {0, 1, 1, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s9_clicks[] = {
    {-1, 0, 0}, {-1, 0, 1},
};
static const MenusAStack menus_a_s9_expected[] = {
    {0, 1, 1, ""}, /* minecraft:stone */
    {-1, 1, 10, ""}, /* minecraft:stone */
};
/* chest damaged sword */
static const MenusAStack menus_a_s10_setup[] = {
    {0, 1050, 1, "01000305"}, /* minecraft:diamond_sword */
    {-1, 1050, 1, ""}, /* minecraft:diamond_sword */
};
static const MenusAClick menus_a_s10_clicks[] = {
    {0, 0, 0},
};
static const MenusAStack menus_a_s10_expected[] = {
    {0, 1050, 1, ""}, /* minecraft:diamond_sword */
    {-1, 1050, 1, "01000305"}, /* minecraft:diamond_sword */
};
/* chest quick move to player */
static const MenusAStack menus_a_s11_setup[] = {
    {0, 1, 30, ""}, /* minecraft:stone */
    {54, 1, 50, ""}, /* minecraft:stone */
    {60, 1, 63, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s11_clicks[] = {
    {0, 0, 1},
};
static const MenusAStack menus_a_s11_expected[] = {
    {54, 1, 64, ""}, /* minecraft:stone */
    {60, 1, 64, ""}, /* minecraft:stone */
    {62, 1, 15, ""}, /* minecraft:stone */
    {1000, 1, 64, ""}, /* minecraft:stone */
    {1006, 1, 64, ""}, /* minecraft:stone */
    {1008, 1, 15, ""}, /* minecraft:stone */
};
/* chest quick move to chest */
static const MenusAStack menus_a_s12_setup[] = {
    {30, 1, 70, ""}, /* minecraft:stone */
    {2, 1, 40, ""}, /* minecraft:stone */
    {0, 55, 5, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s12_clicks[] = {
    {30, 1, 1},
};
static const MenusAStack menus_a_s12_expected[] = {
    {0, 55, 5, ""}, /* minecraft:dirt */
    {1, 1, 46, ""}, /* minecraft:stone */
    {2, 1, 64, ""}, /* minecraft:stone */
};
/* chest quick move full */
static const MenusAStack menus_a_s13_setup[] = {
    {9, 1, 10, ""}, /* minecraft:stone */
    {0, 55, 64, ""}, /* minecraft:dirt */
    {1, 55, 64, ""}, /* minecraft:dirt */
    {2, 55, 64, ""}, /* minecraft:dirt */
    {3, 55, 64, ""}, /* minecraft:dirt */
    {4, 55, 64, ""}, /* minecraft:dirt */
    {5, 55, 64, ""}, /* minecraft:dirt */
    {6, 55, 64, ""}, /* minecraft:dirt */
    {7, 55, 64, ""}, /* minecraft:dirt */
    {8, 55, 64, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s13_clicks[] = {
    {9, 0, 1},
};
static const MenusAStack menus_a_s13_expected[] = {
    {0, 55, 64, ""}, /* minecraft:dirt */
    {1, 55, 64, ""}, /* minecraft:dirt */
    {2, 55, 64, ""}, /* minecraft:dirt */
    {3, 55, 64, ""}, /* minecraft:dirt */
    {4, 55, 64, ""}, /* minecraft:dirt */
    {5, 55, 64, ""}, /* minecraft:dirt */
    {6, 55, 64, ""}, /* minecraft:dirt */
    {7, 55, 64, ""}, /* minecraft:dirt */
    {8, 55, 64, ""}, /* minecraft:dirt */
    {9, 1, 10, ""}, /* minecraft:stone */
    {1009, 1, 10, ""}, /* minecraft:stone */
};
/* chest6 quick move unstackable */
static const MenusAStack menus_a_s14_setup[] = {
    {53, 1050, 1, ""}, /* minecraft:diamond_sword */
    {54, 1050, 1, ""}, /* minecraft:diamond_sword */
};
static const MenusAClick menus_a_s14_clicks[] = {
    {53, 0, 1},
};
static const MenusAStack menus_a_s14_expected[] = {
    {54, 1050, 1, ""}, /* minecraft:diamond_sword */
    {89, 1050, 1, ""}, /* minecraft:diamond_sword */
    {1008, 1050, 1, ""}, /* minecraft:diamond_sword */
    {1009, 1050, 1, ""}, /* minecraft:diamond_sword */
};
/* chest swap hotbar empty */
static const MenusAStack menus_a_s15_setup[] = {
    {0, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s15_clicks[] = {
    {0, 2, 2},
};
static const MenusAStack menus_a_s15_expected[] = {
    {56, 1, 10, ""}, /* minecraft:stone */
    {1002, 1, 10, ""}, /* minecraft:stone */
};
/* chest swap into empty */
static const MenusAStack menus_a_s16_setup[] = {
    {1002, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s16_clicks[] = {
    {0, 2, 2},
};
static const MenusAStack menus_a_s16_expected[] = {
    {0, 1, 10, ""}, /* minecraft:stone */
};
/* chest swap both */
static const MenusAStack menus_a_s17_setup[] = {
    {1002, 1, 10, ""}, /* minecraft:stone */
    {0, 1012, 2, ""}, /* minecraft:diamond */
};
static const MenusAClick menus_a_s17_clicks[] = {
    {0, 2, 2},
};
static const MenusAStack menus_a_s17_expected[] = {
    {0, 1, 10, ""}, /* minecraft:stone */
    {56, 1012, 2, ""}, /* minecraft:diamond */
    {1002, 1012, 2, ""}, /* minecraft:diamond */
};
/* chest swap offhand */
static const MenusAStack menus_a_s18_setup[] = {
    {1040, 1446, 1, ""}, /* minecraft:shield */
    {0, 1012, 2, ""}, /* minecraft:diamond */
};
static const MenusAClick menus_a_s18_clicks[] = {
    {0, 40, 2},
};
static const MenusAStack menus_a_s18_expected[] = {
    {0, 1446, 1, ""}, /* minecraft:shield */
    {1040, 1012, 2, ""}, /* minecraft:diamond */
};
/* chest swap same slot */
static const MenusAStack menus_a_s19_setup[] = {
    {1003, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s19_clicks[] = {
    {57, 3, 2},
};
static const MenusAStack menus_a_s19_expected[] = {
    {57, 1, 10, ""}, /* minecraft:stone */
    {1003, 1, 10, ""}, /* minecraft:stone */
};
/* chest swap bad button */
static const MenusAStack menus_a_s20_setup[] = {
    {1003, 1, 10, ""}, /* minecraft:stone */
    {0, 55, 1, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s20_clicks[] = {
    {0, 9, 2},
};
static const MenusAStack menus_a_s20_expected[] = {
    {0, 55, 1, ""}, /* minecraft:dirt */
    {57, 1, 10, ""}, /* minecraft:stone */
    {1003, 1, 10, ""}, /* minecraft:stone */
};
/* chest clone survival */
static const MenusAStack menus_a_s21_setup[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s21_clicks[] = {
    {0, 2, 3},
};
static const MenusAStack menus_a_s21_expected[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
};
/* chest clone creative */
static const MenusAStack menus_a_s22_setup[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s22_clicks[] = {
    {0, 2, 3},
};
static const MenusAStack menus_a_s22_expected[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
    {-1, 1, 64, ""}, /* minecraft:stone */
};
/* chest throw one */
static const MenusAStack menus_a_s23_setup[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s23_clicks[] = {
    {0, 0, 4},
};
static const MenusAStack menus_a_s23_expected[] = {
    {0, 1, 2, ""}, /* minecraft:stone */
};
/* chest throw all */
static const MenusAStack menus_a_s24_setup[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s24_clicks[] = {
    {0, 1, 4},
};
/* chest throw carried */
static const MenusAStack menus_a_s25_setup[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
    {-1, 55, 1, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s25_clicks[] = {
    {0, 1, 4},
};
static const MenusAStack menus_a_s25_expected[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
    {-1, 55, 1, ""}, /* minecraft:dirt */
};
/* chest pickup all */
static const MenusAStack menus_a_s26_setup[] = {
    {-1, 1, 5, ""}, /* minecraft:stone */
    {0, 1, 10, ""}, /* minecraft:stone */
    {1, 1, 64, ""}, /* minecraft:stone */
    {2, 55, 5, ""}, /* minecraft:dirt */
    {40, 1, 30, ""}, /* minecraft:stone */
    {50, 1, 30, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s26_clicks[] = {
    {5, 0, 6},
};
static const MenusAStack menus_a_s26_expected[] = {
    {1, 1, 64, ""}, /* minecraft:stone */
    {2, 55, 5, ""}, /* minecraft:dirt */
    {50, 1, 11, ""}, /* minecraft:stone */
    {-1, 1, 64, ""}, /* minecraft:stone */
    {1032, 1, 11, ""}, /* minecraft:stone */
};
/* chest pickup all backwards */
static const MenusAStack menus_a_s27_setup[] = {
    {-1, 1, 5, ""}, /* minecraft:stone */
    {0, 1, 10, ""}, /* minecraft:stone */
    {1, 1, 64, ""}, /* minecraft:stone */
    {40, 1, 30, ""}, /* minecraft:stone */
    {50, 1, 30, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s27_clicks[] = {
    {5, 1, 6},
};
static const MenusAStack menus_a_s27_expected[] = {
    {0, 1, 10, ""}, /* minecraft:stone */
    {1, 1, 64, ""}, /* minecraft:stone */
    {40, 1, 1, ""}, /* minecraft:stone */
    {-1, 1, 64, ""}, /* minecraft:stone */
    {1022, 1, 1, ""}, /* minecraft:stone */
};
/* chest drag even */
static const MenusAStack menus_a_s28_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
    {1, 1, 2, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s28_clicks[] = {
    {-999, 0, 5}, {0, 1, 5}, {1, 1, 5}, {2, 1, 5}, {-999, 2, 5},
};
static const MenusAStack menus_a_s28_expected[] = {
    {0, 1, 3, ""}, /* minecraft:stone */
    {1, 1, 5, ""}, /* minecraft:stone */
    {2, 1, 3, ""}, /* minecraft:stone */
    {-1, 1, 1, ""}, /* minecraft:stone */
};
/* chest drag one each */
static const MenusAStack menus_a_s29_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s29_clicks[] = {
    {-999, 4, 5}, {0, 5, 5}, {1, 5, 5}, {2, 5, 5}, {-999, 6, 5},
};
static const MenusAStack menus_a_s29_expected[] = {
    {0, 1, 1, ""}, /* minecraft:stone */
    {1, 1, 1, ""}, /* minecraft:stone */
    {2, 1, 1, ""}, /* minecraft:stone */
    {-1, 1, 7, ""}, /* minecraft:stone */
};
/* chest drag clone survival */
static const MenusAStack menus_a_s30_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s30_clicks[] = {
    {-999, 8, 5}, {0, 9, 5}, {1, 9, 5}, {-999, 10, 5},
};
static const MenusAStack menus_a_s30_expected[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
/* chest drag clone creative */
static const MenusAStack menus_a_s31_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s31_clicks[] = {
    {-999, 8, 5}, {0, 9, 5}, {1, 9, 5}, {-999, 10, 5},
};
static const MenusAStack menus_a_s31_expected[] = {
    {0, 1, 64, ""}, /* minecraft:stone */
    {1, 1, 64, ""}, /* minecraft:stone */
};
/* chest drag single slot */
static const MenusAStack menus_a_s32_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s32_clicks[] = {
    {-999, 0, 5}, {4, 1, 5}, {-999, 2, 5},
};
static const MenusAStack menus_a_s32_expected[] = {
    {4, 1, 10, ""}, /* minecraft:stone */
};
/* chest drag too few */
static const MenusAStack menus_a_s33_setup[] = {
    {-1, 1, 2, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s33_clicks[] = {
    {-999, 0, 5}, {0, 1, 5}, {1, 1, 5}, {2, 1, 5}, {-999, 2, 5},
};
static const MenusAStack menus_a_s33_expected[] = {
    {0, 1, 1, ""}, /* minecraft:stone */
    {1, 1, 1, ""}, /* minecraft:stone */
};
/* chest drag interrupted */
static const MenusAStack menus_a_s34_setup[] = {
    {-1, 1, 10, ""}, /* minecraft:stone */
    {7, 1, 1, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s34_clicks[] = {
    {-999, 0, 5}, {0, 1, 5}, {7, 0, 0}, {1, 1, 5}, {-999, 2, 5}, {7, 0, 0},
};
static const MenusAStack menus_a_s34_expected[] = {
    {7, 1, 11, ""}, /* minecraft:stone */
};
/* inventory quick move helmet */
static const MenusAStack menus_a_s35_setup[] = {
    {20, 1080, 1, ""}, /* minecraft:iron_helmet */
    {21, 1083, 1, ""}, /* minecraft:iron_boots */
    {22, 974, 1, ""}, /* minecraft:elytra */
};
static const MenusAClick menus_a_s35_clicks[] = {
    {20, 0, 1}, {21, 0, 1}, {22, 0, 1},
};
static const MenusAStack menus_a_s35_expected[] = {
    {5, 1080, 1, ""}, /* minecraft:iron_helmet */
    {6, 974, 1, ""}, /* minecraft:elytra */
    {8, 1083, 1, ""}, /* minecraft:iron_boots */
    {1036, 1083, 1, ""}, /* minecraft:iron_boots */
    {1038, 974, 1, ""}, /* minecraft:elytra */
    {1039, 1080, 1, ""}, /* minecraft:iron_helmet */
};
/* inventory quick move occupied armor */
static const MenusAStack menus_a_s36_setup[] = {
    {5, 1084, 1, ""}, /* minecraft:diamond_helmet */
    {20, 1080, 1, ""}, /* minecraft:iron_helmet */
};
static const MenusAClick menus_a_s36_clicks[] = {
    {20, 0, 1},
};
static const MenusAStack menus_a_s36_expected[] = {
    {5, 1084, 1, ""}, /* minecraft:diamond_helmet */
    {36, 1080, 1, ""}, /* minecraft:iron_helmet */
    {1000, 1080, 1, ""}, /* minecraft:iron_helmet */
    {1039, 1084, 1, ""}, /* minecraft:diamond_helmet */
};
/* inventory quick move shield */
static const MenusAStack menus_a_s37_setup[] = {
    {37, 1446, 1, ""}, /* minecraft:shield */
    {38, 1454, 1, ""}, /* minecraft:totem_of_undying */
};
static const MenusAClick menus_a_s37_clicks[] = {
    {37, 0, 1}, {38, 0, 1},
};
static const MenusAStack menus_a_s37_expected[] = {
    {9, 1454, 1, ""}, /* minecraft:totem_of_undying */
    {45, 1446, 1, ""}, /* minecraft:shield */
    {1009, 1454, 1, ""}, /* minecraft:totem_of_undying */
    {1040, 1446, 1, ""}, /* minecraft:shield */
};
/* inventory armor rejects */
static const MenusAStack menus_a_s38_setup[] = {
    {-1, 1, 1, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s38_clicks[] = {
    {5, 0, 0}, {45, 0, 0},
};
static const MenusAStack menus_a_s38_expected[] = {
    {45, 1, 1, ""}, /* minecraft:stone */
    {1040, 1, 1, ""}, /* minecraft:stone */
};
/* inventory armor wrong slot */
static const MenusAStack menus_a_s39_setup[] = {
    {-1, 1083, 1, ""}, /* minecraft:iron_boots */
};
static const MenusAClick menus_a_s39_clicks[] = {
    {5, 0, 0}, {8, 0, 0},
};
static const MenusAStack menus_a_s39_expected[] = {
    {8, 1083, 1, ""}, /* minecraft:iron_boots */
    {1036, 1083, 1, ""}, /* minecraft:iron_boots */
};
/* inventory binding curse survival */
static const MenusAStack menus_a_s40_setup[] = {
    {5, 1080, 1, "01000d010201"}, /* minecraft:iron_helmet */
};
static const MenusAClick menus_a_s40_clicks[] = {
    {5, 0, 0}, {5, 0, 1}, {5, 2, 2},
};
static const MenusAStack menus_a_s40_expected[] = {
    {5, 1080, 1, "01000d010201"}, /* minecraft:iron_helmet */
    {1039, 1080, 1, "01000d010201"}, /* minecraft:iron_helmet */
};
/* inventory binding curse creative */
static const MenusAStack menus_a_s41_setup[] = {
    {5, 1080, 1, "01000d010201"}, /* minecraft:iron_helmet */
};
static const MenusAClick menus_a_s41_clicks[] = {
    {5, 0, 0},
};
static const MenusAStack menus_a_s41_expected[] = {
    {-1, 1080, 1, "01000d010201"}, /* minecraft:iron_helmet */
};
/* inventory craft result */
static const MenusAStack menus_a_s42_setup[] = {
    {1, 63, 2, ""}, /* minecraft:oak_planks */
    {2, 63, 1, ""}, /* minecraft:oak_planks */
    {3, 63, 1, ""}, /* minecraft:oak_planks */
    {4, 63, 3, ""}, /* minecraft:oak_planks */
    {0, 405, 1, ""}, /* minecraft:crafting_table */
};
static const MenusAClick menus_a_s42_clicks[] = {
    {0, 0, 0},
};
static const MenusAStack menus_a_s42_expected[] = {
    {1, 63, 1, ""}, /* minecraft:oak_planks */
    {4, 63, 2, ""}, /* minecraft:oak_planks */
    {-1, 405, 1, ""}, /* minecraft:crafting_table */
};
/* inventory craft remainder */
static const MenusAStack menus_a_s43_setup[] = {
    {2, 1134, 1, ""}, /* minecraft:milk_bucket */
    {4, 1217, 1, ""}, /* minecraft:sugar */
    {0, 1218, 1, ""}, /* minecraft:cake */
};
static const MenusAClick menus_a_s43_clicks[] = {
    {0, 0, 1},
};
static const MenusAStack menus_a_s43_expected[] = {
    {2, 1128, 1, ""}, /* minecraft:bucket */
    {44, 1218, 1, ""}, /* minecraft:cake */
    {1008, 1218, 1, ""}, /* minecraft:cake */
};
/* inventory craft remainder full */
static const MenusAStack menus_a_s44_setup[] = {
    {2, 1533, 2, ""}, /* minecraft:honey_bottle */
    {0, 1217, 3, ""}, /* minecraft:sugar */
    {9, 1270, 63, ""}, /* minecraft:glass_bottle */
};
static const MenusAClick menus_a_s44_clicks[] = {
    {0, 0, 0},
};
static const MenusAStack menus_a_s44_expected[] = {
    {2, 1533, 1, ""}, /* minecraft:honey_bottle */
    {9, 1270, 64, ""}, /* minecraft:glass_bottle */
    {-1, 1217, 3, ""}, /* minecraft:sugar */
    {1009, 1270, 64, ""}, /* minecraft:glass_bottle */
};
/* inventory swap result */
static const MenusAStack menus_a_s45_setup[] = {
    {1, 163, 1, ""}, /* minecraft:oak_log */
    {0, 63, 4, ""}, /* minecraft:oak_planks */
};
static const MenusAClick menus_a_s45_clicks[] = {
    {0, 4, 2},
};
static const MenusAStack menus_a_s45_expected[] = {
    {40, 63, 4, ""}, /* minecraft:oak_planks */
    {1004, 63, 4, ""}, /* minecraft:oak_planks */
};
/* inventory pickup all skips result */
static const MenusAStack menus_a_s46_setup[] = {
    {-1, 63, 4, ""}, /* minecraft:oak_planks */
    {0, 63, 4, ""}, /* minecraft:oak_planks */
    {20, 63, 4, ""}, /* minecraft:oak_planks */
};
static const MenusAClick menus_a_s46_clicks[] = {
    {10, 0, 6},
};
static const MenusAStack menus_a_s46_expected[] = {
    {0, 63, 4, ""}, /* minecraft:oak_planks */
    {-1, 63, 8, ""}, /* minecraft:oak_planks */
};
/* inventory quick move hotbar */
static const MenusAStack menus_a_s47_setup[] = {
    {36, 1, 20, ""}, /* minecraft:stone */
    {10, 1, 60, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s47_clicks[] = {
    {36, 0, 1},
};
static const MenusAStack menus_a_s47_expected[] = {
    {9, 1, 16, ""}, /* minecraft:stone */
    {10, 1, 64, ""}, /* minecraft:stone */
    {1009, 1, 16, ""}, /* minecraft:stone */
    {1010, 1, 64, ""}, /* minecraft:stone */
};
/* dispenser quick move */
static const MenusAStack menus_a_s48_setup[] = {
    {4, 1009, 20, ""}, /* minecraft:arrow */
    {30, 1009, 50, ""}, /* minecraft:arrow */
};
static const MenusAClick menus_a_s48_clicks[] = {
    {4, 0, 1}, {30, 0, 1},
};
static const MenusAStack menus_a_s48_expected[] = {
    {0, 1009, 64, ""}, /* minecraft:arrow */
    {44, 1009, 6, ""}, /* minecraft:arrow */
    {1008, 1009, 6, ""}, /* minecraft:arrow */
};
/* hopper quick move */
static const MenusAStack menus_a_s49_setup[] = {
    {0, 1, 10, ""}, /* minecraft:stone */
    {20, 55, 7, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s49_clicks[] = {
    {0, 0, 1}, {20, 0, 1},
};
static const MenusAStack menus_a_s49_expected[] = {
    {0, 55, 7, ""}, /* minecraft:dirt */
    {40, 1, 10, ""}, /* minecraft:stone */
    {1008, 1, 10, ""}, /* minecraft:stone */
};
/* shulker rejects shulker */
static const MenusAStack menus_a_s50_setup[] = {
    {-1, 671, 1, ""}, /* minecraft:red_shulker_box */
    {40, 656, 1, ""}, /* minecraft:shulker_box */
    {41, 1, 5, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s50_clicks[] = {
    {0, 0, 0}, {40, 0, 1}, {41, 0, 1},
};
static const MenusAStack menus_a_s50_expected[] = {
    {0, 1, 5, ""}, /* minecraft:stone */
    {40, 656, 1, ""}, /* minecraft:shulker_box */
    {-1, 671, 1, ""}, /* minecraft:red_shulker_box */
    {1022, 656, 1, ""}, /* minecraft:shulker_box */
};
/* crafting result positioned */
static const MenusAStack menus_a_s51_setup[] = {
    {5, 1129, 1, ""}, /* minecraft:water_bucket */
    {6, 1217, 2, ""}, /* minecraft:sugar */
    {8, 1, 1, ""}, /* minecraft:stone */
    {9, 1, 1, ""}, /* minecraft:stone */
    {0, 55, 1, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s51_clicks[] = {
    {0, 1, 0},
};
static const MenusAStack menus_a_s51_expected[] = {
    {5, 1128, 1, ""}, /* minecraft:bucket */
    {6, 1217, 1, ""}, /* minecraft:sugar */
    {-1, 55, 1, ""}, /* minecraft:dirt */
};
/* crafting quick move result */
static const MenusAStack menus_a_s52_setup[] = {
    {1, 163, 2, ""}, /* minecraft:oak_log */
    {0, 63, 4, ""}, /* minecraft:oak_planks */
    {40, 63, 62, ""}, /* minecraft:oak_planks */
};
static const MenusAClick menus_a_s52_clicks[] = {
    {0, 0, 1},
};
static const MenusAStack menus_a_s52_expected[] = {
    {1, 163, 1, ""}, /* minecraft:oak_log */
    {40, 63, 64, ""}, /* minecraft:oak_planks */
    {45, 63, 2, ""}, /* minecraft:oak_planks */
    {1003, 63, 64, ""}, /* minecraft:oak_planks */
    {1008, 63, 2, ""}, /* minecraft:oak_planks */
};
/* crafting quick move to grid */
static const MenusAStack menus_a_s53_setup[] = {
    {20, 163, 5, ""}, /* minecraft:oak_log */
    {40, 1060, 5, ""}, /* minecraft:stick */
    {1, 1060, 1, ""}, /* minecraft:stick */
};
static const MenusAClick menus_a_s53_clicks[] = {
    {20, 0, 1}, {40, 0, 1},
};
static const MenusAStack menus_a_s53_expected[] = {
    {1, 1060, 6, ""}, /* minecraft:stick */
    {2, 163, 5, ""}, /* minecraft:oak_log */
};
/* crafter disabled slot */
static const MenusAStack menus_a_s54_setup[] = {
    {-1, 1, 4, ""}, /* minecraft:stone */
    {30, 55, 3, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s54_clicks[] = {
    {0, 0, -2}, {2, 0, -2}, {2, 1, -2}, {0, 0, 0}, {1, 0, 0}, {30, 0, 1},
};
static const MenusAStack menus_a_s54_expected[] = {
    {1, 1, 4, ""}, /* minecraft:stone */
    {2, 55, 3, ""}, /* minecraft:dirt */
};
/* crafter result */
static const MenusAStack menus_a_s55_setup[] = {
    {45, 1, 1, ""}, /* minecraft:stone */
    {4, 55, 64, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s55_clicks[] = {
    {45, 0, 0}, {45, 0, 1}, {4, 0, 1},
};
static const MenusAStack menus_a_s55_expected[] = {
    {44, 55, 64, ""}, /* minecraft:dirt */
    {45, 1, 1, ""}, /* minecraft:stone */
    {1008, 55, 64, ""}, /* minecraft:dirt */
};
/* furnace quick move */
static const MenusAStack menus_a_s56_setup[] = {
    {10, 1017, 5, ""}, /* minecraft:raw_iron */
    {11, 1010, 8, ""}, /* minecraft:coal */
    {12, 1, 3, ""}, /* minecraft:stone */
    {33, 55, 2, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s56_clicks[] = {
    {10, 0, 1}, {11, 0, 1}, {12, 0, 1}, {33, 0, 1},
};
static const MenusAStack menus_a_s56_expected[] = {
    {0, 1017, 5, ""}, /* minecraft:raw_iron */
    {1, 1010, 8, ""}, /* minecraft:coal */
    {3, 55, 2, ""}, /* minecraft:dirt */
    {30, 1, 3, ""}, /* minecraft:stone */
    {1000, 1, 3, ""}, /* minecraft:stone */
    {1009, 55, 2, ""}, /* minecraft:dirt */
};
/* furnace buckets */
static const MenusAStack menus_a_s57_setup[] = {
    {-1, 1128, 5, ""}, /* minecraft:bucket */
    {20, 1128, 3, ""}, /* minecraft:bucket */
};
static const MenusAClick menus_a_s57_clicks[] = {
    {1, 0, 0}, {20, 0, 1}, {2, 0, 0},
};
static const MenusAStack menus_a_s57_expected[] = {
    {1, 1128, 1, ""}, /* minecraft:bucket */
    {30, 1128, 3, ""}, /* minecraft:bucket */
    {-1, 1128, 4, ""}, /* minecraft:bucket */
    {1000, 1128, 3, ""}, /* minecraft:bucket */
};
/* furnace result */
static const MenusAStack menus_a_s58_setup[] = {
    {2, 1018, 5, ""}, /* minecraft:iron_ingot */
    {3, 1018, 62, ""}, /* minecraft:iron_ingot */
};
static const MenusAClick menus_a_s58_clicks[] = {
    {2, 0, 1},
};
static const MenusAStack menus_a_s58_expected[] = {
    {3, 1018, 64, ""}, /* minecraft:iron_ingot */
    {38, 1018, 3, ""}, /* minecraft:iron_ingot */
    {1008, 1018, 3, ""}, /* minecraft:iron_ingot */
    {1009, 1018, 64, ""}, /* minecraft:iron_ingot */
};
/* blast furnace quick move */
static const MenusAStack menus_a_s59_setup[] = {
    {10, 1017, 5, ""}, /* minecraft:raw_iron */
    {11, 1260, 2, ""}, /* minecraft:beef */
};
static const MenusAClick menus_a_s59_clicks[] = {
    {10, 0, 1}, {11, 0, 1},
};
static const MenusAStack menus_a_s59_expected[] = {
    {0, 1017, 5, ""}, /* minecraft:raw_iron */
    {30, 1260, 2, ""}, /* minecraft:beef */
    {1000, 1260, 2, ""}, /* minecraft:beef */
};
/* smoker quick move */
static const MenusAStack menus_a_s60_setup[] = {
    {10, 1017, 5, ""}, /* minecraft:raw_iron */
    {11, 1260, 2, ""}, /* minecraft:beef */
};
static const MenusAClick menus_a_s60_clicks[] = {
    {10, 0, 1}, {11, 0, 1},
};
static const MenusAStack menus_a_s60_expected[] = {
    {0, 1260, 2, ""}, /* minecraft:beef */
    {30, 1017, 5, ""}, /* minecraft:raw_iron */
    {1000, 1017, 5, ""}, /* minecraft:raw_iron */
};
/* brewing quick move */
static const MenusAStack menus_a_s61_setup[] = {
    {10, 1271, 1, ""}, /* minecraft:potion */
    {11, 1271, 1, ""}, /* minecraft:potion */
    {12, 1274, 70, ""}, /* minecraft:blaze_powder */
    {13, 1269, 3, ""}, /* minecraft:nether_wart */
    {14, 1270, 2, ""}, /* minecraft:glass_bottle */
};
static const MenusAClick menus_a_s61_clicks[] = {
    {10, 0, 1}, {11, 0, 1}, {12, 0, 1}, {13, 0, 1}, {14, 0, 1},
};
static const MenusAStack menus_a_s61_expected[] = {
    {0, 1271, 1, ""}, /* minecraft:potion */
    {1, 1271, 1, ""}, /* minecraft:potion */
    {2, 1270, 1, ""}, /* minecraft:glass_bottle */
    {3, 1269, 3, ""}, /* minecraft:nether_wart */
    {4, 1274, 64, ""}, /* minecraft:blaze_powder */
    {12, 1274, 6, ""}, /* minecraft:blaze_powder */
    {14, 1270, 1, ""}, /* minecraft:glass_bottle */
    {1016, 1274, 6, ""}, /* minecraft:blaze_powder */
    {1018, 1270, 1, ""}, /* minecraft:glass_bottle */
};
/* brewing fuel then reagent */
static const MenusAStack menus_a_s62_setup[] = {
    {4, 1274, 64, ""}, /* minecraft:blaze_powder */
    {10, 1274, 5, ""}, /* minecraft:blaze_powder */
};
static const MenusAClick menus_a_s62_clicks[] = {
    {10, 0, 1},
};
static const MenusAStack menus_a_s62_expected[] = {
    {3, 1274, 5, ""}, /* minecraft:blaze_powder */
    {4, 1274, 64, ""}, /* minecraft:blaze_powder */
};
/* brewing potion slots */
static const MenusAStack menus_a_s63_setup[] = {
    {-1, 1270, 3, ""}, /* minecraft:glass_bottle */
    {10, 1271, 1, ""}, /* minecraft:potion */
};
static const MenusAClick menus_a_s63_clicks[] = {
    {0, 0, 0}, {10, 0, 1}, {3, 0, 0}, {1, 1, 0},
};
static const MenusAStack menus_a_s63_expected[] = {
    {0, 1270, 1, ""}, /* minecraft:glass_bottle */
    {1, 1271, 1, ""}, /* minecraft:potion */
    {-1, 1270, 2, ""}, /* minecraft:glass_bottle */
};
/* beacon quick move */
static const MenusAStack menus_a_s64_setup[] = {
    {10, 1012, 2, ""}, /* minecraft:diamond */
    {11, 1013, 1, ""}, /* minecraft:emerald */
    {12, 55, 1, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s64_clicks[] = {
    {10, 0, 1}, {11, 0, 1}, {12, 0, 1}, {0, 0, 1},
};
static const MenusAStack menus_a_s64_expected[] = {
    {28, 1012, 2, ""}, /* minecraft:diamond */
    {29, 55, 1, ""}, /* minecraft:dirt */
    {36, 1013, 1, ""}, /* minecraft:emerald */
    {1000, 1012, 2, ""}, /* minecraft:diamond */
    {1001, 55, 1, ""}, /* minecraft:dirt */
    {1008, 1013, 1, ""}, /* minecraft:emerald */
};
/* beacon swap split */
static const MenusAStack menus_a_s65_setup[] = {
    {1001, 1012, 5, ""}, /* minecraft:diamond */
    {0, 1018, 1, ""}, /* minecraft:iron_ingot */
};
static const MenusAClick menus_a_s65_clicks[] = {
    {0, 1, 2}, {0, 1, 2},
};
static const MenusAStack menus_a_s65_expected[] = {
    {0, 1012, 1, ""}, /* minecraft:diamond */
    {28, 1018, 1, ""}, /* minecraft:iron_ingot */
    {29, 1012, 4, ""}, /* minecraft:diamond */
    {1000, 1018, 1, ""}, /* minecraft:iron_ingot */
    {1001, 1012, 4, ""}, /* minecraft:diamond */
};
/* beacon swap into empty */
static const MenusAStack menus_a_s66_setup[] = {
    {1001, 1022, 5, ""}, /* minecraft:gold_ingot */
};
static const MenusAClick menus_a_s66_clicks[] = {
    {0, 1, 2},
};
static const MenusAStack menus_a_s66_expected[] = {
    {0, 1022, 1, ""}, /* minecraft:gold_ingot */
    {29, 1022, 4, ""}, /* minecraft:gold_ingot */
    {1001, 1022, 4, ""}, /* minecraft:gold_ingot */
};
/* horse quick move */
static const MenusAStack menus_a_s67_setup[] = {
    {10, 949, 1, ""}, /* minecraft:saddle */
    {11, 1409, 1, ""}, /* minecraft:diamond_horse_armor */
    {12, 1, 1, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s67_clicks[] = {
    {10, 0, 1}, {11, 0, 1}, {12, 0, 1}, {0, 0, 1},
};
static const MenusAStack menus_a_s67_expected[] = {
    {1, 1409, 1, ""}, /* minecraft:diamond_horse_armor */
    {29, 1, 1, ""}, /* minecraft:stone */
    {37, 949, 1, ""}, /* minecraft:saddle */
    {1000, 1, 1, ""}, /* minecraft:stone */
    {1008, 949, 1, ""}, /* minecraft:saddle */
};
/* donkey quick move */
static const MenusAStack menus_a_s68_setup[] = {
    {30, 949, 1, ""}, /* minecraft:saddle */
    {31, 1, 5, ""}, /* minecraft:stone */
    {50, 55, 1, ""}, /* minecraft:dirt */
};
static const MenusAClick menus_a_s68_clicks[] = {
    {30, 0, 1}, {31, 0, 1}, {50, 0, 1}, {2, 0, 1},
};
static const MenusAStack menus_a_s68_expected[] = {
    {0, 949, 1, ""}, /* minecraft:saddle */
    {3, 55, 1, ""}, /* minecraft:dirt */
    {52, 1, 5, ""}, /* minecraft:stone */
    {1008, 1, 5, ""}, /* minecraft:stone */
};
/* bundle carried takes */
static const MenusAStack menus_a_s69_setup[] = {
    {-1, 1153, 1, ""}, /* minecraft:bundle */
    {0, 1, 10, ""}, /* minecraft:stone */
    {1, 1265, 16, ""}, /* minecraft:ender_pearl */
};
static const MenusAClick menus_a_s69_clicks[] = {
    {0, 0, 0}, {1, 0, 0},
};
static const MenusAStack menus_a_s69_expected[] = {
    {1, 1265, 3, ""}, /* minecraft:ender_pearl */
    {-1, 1153, 1, "01003402f1090d0000010a0000"}, /* minecraft:bundle */
};
/* bundle carried full */
static const MenusAStack menus_a_s70_setup[] = {
    {-1, 1153, 1, "01003401013c0000"}, /* minecraft:bundle */
    {0, 55, 64, ""}, /* minecraft:dirt */
    {1, 671, 1, ""}, /* minecraft:red_shulker_box */
};
static const MenusAClick menus_a_s70_clicks[] = {
    {0, 0, 0}, {1, 0, 0},
};
static const MenusAStack menus_a_s70_expected[] = {
    {0, 55, 60, ""}, /* minecraft:dirt */
    {1, 671, 1, ""}, /* minecraft:red_shulker_box */
    {-1, 1153, 1, "0100340237040000013c0000"}, /* minecraft:bundle */
};
/* bundle carried gives */
static const MenusAStack menus_a_s71_setup[] = {
    {-1, 1153, 1, "01003402010a000037050000"}, /* minecraft:bundle */
};
static const MenusAClick menus_a_s71_clicks[] = {
    {0, 1, 0}, {1, 1, 0}, {2, 1, 0},
};
static const MenusAStack menus_a_s71_expected[] = {
    {0, 1, 10, ""}, /* minecraft:stone */
    {1, 55, 5, ""}, /* minecraft:dirt */
    {-1, 1153, 1, ""}, /* minecraft:bundle */
};
/* bundle clicked inserts */
static const MenusAStack menus_a_s72_setup[] = {
    {0, 1153, 1, "01003401010a0000"}, /* minecraft:bundle */
    {-1, 1, 70, ""}, /* minecraft:stone */
};
static const MenusAClick menus_a_s72_clicks[] = {
    {0, 0, 0},
};
static const MenusAStack menus_a_s72_expected[] = {
    {0, 1153, 1, "0100340101400000"}, /* minecraft:bundle */
    {-1, 1, 16, ""}, /* minecraft:stone */
};
/* bundle clicked removes */
static const MenusAStack menus_a_s73_setup[] = {
    {0, 1153, 1, "0100340237030000010a0000"}, /* minecraft:bundle */
};
static const MenusAClick menus_a_s73_clicks[] = {
    {0, 1, 0},
};
static const MenusAStack menus_a_s73_expected[] = {
    {0, 1153, 1, "01003401010a0000"}, /* minecraft:bundle */
    {-1, 55, 3, ""}, /* minecraft:dirt */
};
/* bundle clicked pickup */
static const MenusAStack menus_a_s74_setup[] = {
    {0, 1153, 1, "0100340137030000"}, /* minecraft:bundle */
};
static const MenusAClick menus_a_s74_clicks[] = {
    {0, 0, 0},
};
static const MenusAStack menus_a_s74_expected[] = {
    {-1, 1153, 1, "0100340137030000"}, /* minecraft:bundle */
};
/* bundle nested */
static const MenusAStack menus_a_s75_setup[] = {
    {-1, 1153, 1, "010034018109010100340101200000"}, /* minecraft:bundle */
    {0, 1, 64, ""}, /* minecraft:stone */
    {1, 1153, 1, ""}, /* minecraft:bundle */
};
static const MenusAClick menus_a_s75_clicks[] = {
    {0, 0, 0}, {1, 0, 0},
};
static const MenusAStack menus_a_s75_expected[] = {
    {0, 1, 36, ""}, /* minecraft:stone */
    {1, 1153, 1, ""}, /* minecraft:bundle */
    {-1, 1153, 1, "01003402011c00008109010100340101200000"}, /* minecraft:bundle */
};
/* bundle result slot */
static const MenusAStack menus_a_s76_setup[] = {
    {-1, 1153, 1, ""}, /* minecraft:bundle */
    {1, 163, 1, ""}, /* minecraft:oak_log */
    {0, 63, 4, ""}, /* minecraft:oak_planks */
};
static const MenusAClick menus_a_s76_clicks[] = {
    {0, 0, 0},
};
static const MenusAStack menus_a_s76_expected[] = {
    {-1, 1153, 1, "010034013f040000"}, /* minecraft:bundle */
};
static const MenusAScenario menus_a_scenarios[] = {
    {"chest pickup left", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s0_setup, 1, menus_a_s0_clicks, 1, menus_a_s0_expected, 1},
    {"chest pickup right odd", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s1_setup, 1, menus_a_s1_clicks, 1, menus_a_s1_expected, 2},
    {"chest place all", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s2_setup, 1, menus_a_s2_clicks, 1, menus_a_s2_expected, 1},
    {"chest place one", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s3_setup, 1, menus_a_s3_clicks, 2, menus_a_s3_expected, 2},
    {"chest merge capped", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s4_setup, 2, menus_a_s4_clicks, 1, menus_a_s4_expected, 2},
    {"chest swap different", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s5_setup, 2, menus_a_s5_clicks, 1, menus_a_s5_expected, 2},
    {"chest full same item", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s6_setup, 2, menus_a_s6_clicks, 1, menus_a_s6_expected, 2},
    {"chest swap over max", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s7_setup, 2, menus_a_s7_clicks, 1, menus_a_s7_expected, 2},
    {"chest outside", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s8_setup, 1, menus_a_s8_clicks, 3, NULL, 0},
    {"chest negative slot", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s9_setup, 2, menus_a_s9_clicks, 2, menus_a_s9_expected, 2},
    {"chest damaged sword", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s10_setup, 2, menus_a_s10_clicks, 1, menus_a_s10_expected, 2},
    {"chest quick move to player", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s11_setup, 3, menus_a_s11_clicks, 1, menus_a_s11_expected, 6},
    {"chest quick move to chest", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s12_setup, 3, menus_a_s12_clicks, 1, menus_a_s12_expected, 3},
    {"chest quick move full", MC_MENU_GENERIC_9X1, 0, false,
        menus_a_s13_setup, 10, menus_a_s13_clicks, 1, menus_a_s13_expected, 11},
    {"chest6 quick move unstackable", MC_MENU_GENERIC_9X6, 0, false,
        menus_a_s14_setup, 2, menus_a_s14_clicks, 1, menus_a_s14_expected, 4},
    {"chest swap hotbar empty", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s15_setup, 1, menus_a_s15_clicks, 1, menus_a_s15_expected, 2},
    {"chest swap into empty", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s16_setup, 1, menus_a_s16_clicks, 1, menus_a_s16_expected, 1},
    {"chest swap both", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s17_setup, 2, menus_a_s17_clicks, 1, menus_a_s17_expected, 3},
    {"chest swap offhand", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s18_setup, 2, menus_a_s18_clicks, 1, menus_a_s18_expected, 2},
    {"chest swap same slot", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s19_setup, 1, menus_a_s19_clicks, 1, menus_a_s19_expected, 2},
    {"chest swap bad button", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s20_setup, 2, menus_a_s20_clicks, 1, menus_a_s20_expected, 3},
    {"chest clone survival", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s21_setup, 1, menus_a_s21_clicks, 1, menus_a_s21_expected, 1},
    {"chest clone creative", MC_MENU_GENERIC_9X3, 0, true,
        menus_a_s22_setup, 1, menus_a_s22_clicks, 1, menus_a_s22_expected, 2},
    {"chest throw one", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s23_setup, 1, menus_a_s23_clicks, 1, menus_a_s23_expected, 1},
    {"chest throw all", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s24_setup, 1, menus_a_s24_clicks, 1, NULL, 0},
    {"chest throw carried", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s25_setup, 2, menus_a_s25_clicks, 1, menus_a_s25_expected, 2},
    {"chest pickup all", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s26_setup, 6, menus_a_s26_clicks, 1, menus_a_s26_expected, 5},
    {"chest pickup all backwards", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s27_setup, 5, menus_a_s27_clicks, 1, menus_a_s27_expected, 5},
    {"chest drag even", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s28_setup, 2, menus_a_s28_clicks, 5, menus_a_s28_expected, 4},
    {"chest drag one each", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s29_setup, 1, menus_a_s29_clicks, 5, menus_a_s29_expected, 4},
    {"chest drag clone survival", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s30_setup, 1, menus_a_s30_clicks, 4, menus_a_s30_expected, 1},
    {"chest drag clone creative", MC_MENU_GENERIC_9X3, 0, true,
        menus_a_s31_setup, 1, menus_a_s31_clicks, 4, menus_a_s31_expected, 2},
    {"chest drag single slot", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s32_setup, 1, menus_a_s32_clicks, 3, menus_a_s32_expected, 1},
    {"chest drag too few", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s33_setup, 1, menus_a_s33_clicks, 5, menus_a_s33_expected, 2},
    {"chest drag interrupted", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s34_setup, 2, menus_a_s34_clicks, 6, menus_a_s34_expected, 1},
    {"inventory quick move helmet", MC_MENU_INVENTORY, 0, false,
        menus_a_s35_setup, 3, menus_a_s35_clicks, 3, menus_a_s35_expected, 6},
    {"inventory quick move occupied armor", MC_MENU_INVENTORY, 0, false,
        menus_a_s36_setup, 2, menus_a_s36_clicks, 1, menus_a_s36_expected, 4},
    {"inventory quick move shield", MC_MENU_INVENTORY, 0, false,
        menus_a_s37_setup, 2, menus_a_s37_clicks, 2, menus_a_s37_expected, 4},
    {"inventory armor rejects", MC_MENU_INVENTORY, 0, false,
        menus_a_s38_setup, 1, menus_a_s38_clicks, 2, menus_a_s38_expected, 2},
    {"inventory armor wrong slot", MC_MENU_INVENTORY, 0, false,
        menus_a_s39_setup, 1, menus_a_s39_clicks, 2, menus_a_s39_expected, 2},
    {"inventory binding curse survival", MC_MENU_INVENTORY, 0, false,
        menus_a_s40_setup, 1, menus_a_s40_clicks, 3, menus_a_s40_expected, 2},
    {"inventory binding curse creative", MC_MENU_INVENTORY, 0, true,
        menus_a_s41_setup, 1, menus_a_s41_clicks, 1, menus_a_s41_expected, 1},
    {"inventory craft result", MC_MENU_INVENTORY, 0, false,
        menus_a_s42_setup, 5, menus_a_s42_clicks, 1, menus_a_s42_expected, 3},
    {"inventory craft remainder", MC_MENU_INVENTORY, 0, false,
        menus_a_s43_setup, 3, menus_a_s43_clicks, 1, menus_a_s43_expected, 3},
    {"inventory craft remainder full", MC_MENU_INVENTORY, 0, false,
        menus_a_s44_setup, 3, menus_a_s44_clicks, 1, menus_a_s44_expected, 4},
    {"inventory swap result", MC_MENU_INVENTORY, 0, false,
        menus_a_s45_setup, 2, menus_a_s45_clicks, 1, menus_a_s45_expected, 2},
    {"inventory pickup all skips result", MC_MENU_INVENTORY, 0, false,
        menus_a_s46_setup, 3, menus_a_s46_clicks, 1, menus_a_s46_expected, 2},
    {"inventory quick move hotbar", MC_MENU_INVENTORY, 0, false,
        menus_a_s47_setup, 2, menus_a_s47_clicks, 1, menus_a_s47_expected, 4},
    {"dispenser quick move", MC_MENU_GENERIC_3X3, 0, false,
        menus_a_s48_setup, 2, menus_a_s48_clicks, 2, menus_a_s48_expected, 3},
    {"hopper quick move", MC_MENU_HOPPER, 0, false,
        menus_a_s49_setup, 2, menus_a_s49_clicks, 2, menus_a_s49_expected, 3},
    {"shulker rejects shulker", MC_MENU_SHULKER_BOX, 0, false,
        menus_a_s50_setup, 3, menus_a_s50_clicks, 3, menus_a_s50_expected, 4},
    {"crafting result positioned", MC_MENU_CRAFTING, 0, false,
        menus_a_s51_setup, 5, menus_a_s51_clicks, 1, menus_a_s51_expected, 3},
    {"crafting quick move result", MC_MENU_CRAFTING, 0, false,
        menus_a_s52_setup, 3, menus_a_s52_clicks, 1, menus_a_s52_expected, 5},
    {"crafting quick move to grid", MC_MENU_CRAFTING, 0, false,
        menus_a_s53_setup, 3, menus_a_s53_clicks, 2, menus_a_s53_expected, 2},
    {"crafter disabled slot", MC_MENU_CRAFTER_3X3, 0, false,
        menus_a_s54_setup, 2, menus_a_s54_clicks, 6, menus_a_s54_expected, 2},
    {"crafter result", MC_MENU_CRAFTER_3X3, 0, false,
        menus_a_s55_setup, 2, menus_a_s55_clicks, 3, menus_a_s55_expected, 3},
    {"furnace quick move", MC_MENU_FURNACE, 0, false,
        menus_a_s56_setup, 4, menus_a_s56_clicks, 4, menus_a_s56_expected, 6},
    {"furnace buckets", MC_MENU_FURNACE, 0, false,
        menus_a_s57_setup, 2, menus_a_s57_clicks, 3, menus_a_s57_expected, 4},
    {"furnace result", MC_MENU_FURNACE, 0, false,
        menus_a_s58_setup, 2, menus_a_s58_clicks, 1, menus_a_s58_expected, 4},
    {"blast furnace quick move", MC_MENU_BLAST_FURNACE, 0, false,
        menus_a_s59_setup, 2, menus_a_s59_clicks, 2, menus_a_s59_expected, 3},
    {"smoker quick move", MC_MENU_SMOKER, 0, false,
        menus_a_s60_setup, 2, menus_a_s60_clicks, 2, menus_a_s60_expected, 3},
    {"brewing quick move", MC_MENU_BREWING_STAND, 0, false,
        menus_a_s61_setup, 5, menus_a_s61_clicks, 5, menus_a_s61_expected, 9},
    {"brewing fuel then reagent", MC_MENU_BREWING_STAND, 0, false,
        menus_a_s62_setup, 2, menus_a_s62_clicks, 1, menus_a_s62_expected, 2},
    {"brewing potion slots", MC_MENU_BREWING_STAND, 0, false,
        menus_a_s63_setup, 2, menus_a_s63_clicks, 4, menus_a_s63_expected, 3},
    {"beacon quick move", MC_MENU_BEACON, 0, false,
        menus_a_s64_setup, 3, menus_a_s64_clicks, 4, menus_a_s64_expected, 6},
    {"beacon swap split", MC_MENU_BEACON, 0, false,
        menus_a_s65_setup, 2, menus_a_s65_clicks, 2, menus_a_s65_expected, 5},
    {"beacon swap into empty", MC_MENU_BEACON, 0, false,
        menus_a_s66_setup, 1, menus_a_s66_clicks, 1, menus_a_s66_expected, 3},
    {"horse quick move", MC_MENU_HORSE, 0, false,
        menus_a_s67_setup, 3, menus_a_s67_clicks, 4, menus_a_s67_expected, 5},
    {"donkey quick move", MC_MENU_HORSE, 5, false,
        menus_a_s68_setup, 3, menus_a_s68_clicks, 4, menus_a_s68_expected, 4},
    {"bundle carried takes", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s69_setup, 3, menus_a_s69_clicks, 2, menus_a_s69_expected, 2},
    {"bundle carried full", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s70_setup, 3, menus_a_s70_clicks, 2, menus_a_s70_expected, 3},
    {"bundle carried gives", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s71_setup, 1, menus_a_s71_clicks, 3, menus_a_s71_expected, 3},
    {"bundle clicked inserts", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s72_setup, 2, menus_a_s72_clicks, 1, menus_a_s72_expected, 2},
    {"bundle clicked removes", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s73_setup, 1, menus_a_s73_clicks, 1, menus_a_s73_expected, 2},
    {"bundle clicked pickup", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s74_setup, 1, menus_a_s74_clicks, 1, menus_a_s74_expected, 1},
    {"bundle nested", MC_MENU_GENERIC_9X3, 0, false,
        menus_a_s75_setup, 3, menus_a_s75_clicks, 2, menus_a_s75_expected, 3},
    {"bundle result slot", MC_MENU_CRAFTING, 0, false,
        menus_a_s76_setup, 3, menus_a_s76_clicks, 1, menus_a_s76_expected, 1},
};
/* ---- END GENERATED: tools/unit_oracle/menus_a/run.sh ---- */

typedef struct {
    McLocalPlayer *player;
    McInventory inventory;
    Mc777Menu menu;
    Mc777Menu *active;
} MenusAEnv;

/* a heap copy of a string (the inventory tables own their strings) */
static char *menus_a_strdup(const char *text)
{
    const size_t size = strlen(text) + 1U;
    char *copy = malloc(size);
    if (copy != NULL) memcpy(copy, text, size);
    return copy;
}

/* one update_tags tag of the item registry */
static bool menus_a_tag(Mc777Tag *tag, const char *name, const int32_t *ids,
    size_t count)
{
    tag->name = menus_a_strdup(name);
    tag->ids = malloc(count * sizeof(*tag->ids));
    tag->count = count;
    if (tag->name == NULL || tag->ids == NULL) return false;
    memcpy(tag->ids, ids, count * sizeof(*ids));
    return true;
}

/* one update_recipes RecipePropertySet */
static bool menus_a_set(Mc777ItemSet *set, const int32_t *ids, size_t count)
{
    set->items = malloc(count * sizeof(*set->items));
    set->count = count;
    set->present = true;
    if (set->items == NULL) return false;
    memcpy(set->items, ids, count * sizeof(*ids));
    return true;
}

/* the player, its Inventory, the synced tags, enchantment keys and property sets of the scenarios */
static bool menus_a_env_init(MenusAEnv *env, bool creative)
{
    McError error;
    memset(env, 0, sizeof(*env));
    env->player = calloc(1U, sizeof(*env->player));
    Mc777Registry *registries = calloc(2U, sizeof(*registries));
    if (env->player == NULL || registries == NULL) {
        free(registries);
        return false;
    }
    env->player->player.abilities.instabuild = creative;
    env->player->player.game_mode = creative ? MC_GAME_MODE_CREATIVE : 0;
    McInventory *inventory = &env->inventory;
    inventory->player = env->player;
    inventory->enabled_features = MC777_FEATURE_VANILLA;
    inventory->registries = registries;
    inventory->registry_count = 2U;
    bool ok = true;
    registries[0].registry = menus_a_strdup("minecraft:item");
    registries[0].tags = calloc(2U, sizeof(*registries[0].tags));
    registries[0].tag_count = 2U;
    ok = registries[0].registry != NULL && registries[0].tags != NULL
        && menus_a_tag(&registries[0].tags[0], "minecraft:beacon_payment_items",
            menus_a_tag_beacon_payment_items,
            sizeof(menus_a_tag_beacon_payment_items) / sizeof(int32_t))
        && menus_a_tag(&registries[0].tags[1], "minecraft:brewing_potion_inputs",
            menus_a_tag_brewing_potion_inputs,
            sizeof(menus_a_tag_brewing_potion_inputs) / sizeof(int32_t));
    registries[1].registry = menus_a_strdup("minecraft:enchantment");
    registries[1].keys = calloc(MENUS_A_BINDING_CURSE_ID + 1U,
        sizeof(*registries[1].keys));
    registries[1].key_count = MENUS_A_BINDING_CURSE_ID + 1U;
    ok = ok && registries[1].registry != NULL && registries[1].keys != NULL;
    for (size_t i = 0; ok && i <= MENUS_A_BINDING_CURSE_ID; i++) {
        registries[1].keys[i] = menus_a_strdup(i == MENUS_A_BINDING_CURSE_ID
            ? "minecraft:binding_curse" : "minecraft:protection");
        ok = registries[1].keys[i] != NULL;
    }
#define MENUS_A_SET(id, table) \
    menus_a_set(&inventory->recipe_sets[id], table, sizeof(table) / sizeof(int32_t))
    ok = ok && MENUS_A_SET(MC777_RECIPE_SET_FURNACE_INPUT, menus_a_set_furnace)
        && MENUS_A_SET(MC777_RECIPE_SET_BLAST_FURNACE_INPUT, menus_a_set_blast_furnace)
        && MENUS_A_SET(MC777_RECIPE_SET_SMOKER_INPUT, menus_a_set_smoker)
        && MENUS_A_SET(MC777_RECIPE_SET_BREWING_INPUT, menus_a_set_brewing_input)
        && MENUS_A_SET(MC777_RECIPE_SET_BREWING_REAGENT, menus_a_set_brewing_reagent);
#undef MENUS_A_SET
    return ok && mc777_menu_init_inventory(inventory, &inventory->inventory_menu,
        &error);
}

/* releases everything menus_a_env_init and the scenario allocated */
static void menus_a_env_free(MenusAEnv *env)
{
    McInventory *inventory = &env->inventory;
    mc777_menu_free(&env->menu);
    mc777_menu_free(&inventory->inventory_menu);
    for (int i = 0; i < MC777_INV_SIZE; i++) mc777_stack_clear(&inventory->items[i]);
    for (size_t r = 0; inventory->registries != NULL && r < inventory->registry_count; r++) {
        Mc777Registry *registry = &inventory->registries[r];
        for (size_t t = 0; registry->tags != NULL && t < registry->tag_count; t++) {
            free(registry->tags[t].name);
            free(registry->tags[t].ids);
        }
        for (size_t k = 0; registry->keys != NULL && k < registry->key_count; k++) {
            free(registry->keys[k]);
        }
        free(registry->tags);
        free(registry->keys);
        free(registry->registry);
    }
    free(inventory->registries);
    for (int s = 0; s < MC777_RECIPE_SET_COUNT; s++) free(inventory->recipe_sets[s].items);
    free(env->player);
    memset(env, 0, sizeof(*env));
}

/* hex text to bytes (at most capacity) */
static size_t menus_a_unhex(const char *hex, unsigned char *out, size_t capacity)
{
    size_t size = 0;
    for (; hex[0] != '\0' && hex[1] != '\0' && size < capacity; hex += 2) {
        unsigned value = 0;
        for (int i = 0; i < 2; i++) {
            const char c = hex[i];
            value = value * 16U + (unsigned)(c >= 'a' ? c - 'a' + 10 : c - '0');
        }
        out[size++] = (unsigned char)value;
    }
    return size;
}

/* new ItemStack(item, count, patch) of a table entry */
static bool menus_a_stack(const MenusAStack *entry, McItemStack *stack)
{
    unsigned char patch[512];
    McError error;
    const size_t size = menus_a_unhex(entry->patch, patch, sizeof(patch));
    memset(stack, 0, sizeof(*stack));
    return mc777_stack_set(stack, entry->item, entry->count,
        size != 0U ? patch : NULL, size, &error);
}

/* the stack a table slot code names */
static const McItemStack *menus_a_lookup(MenusAEnv *env, int32_t slot)
{
    if (slot == -1) return &env->active->carried;
    if (slot >= 1000) return mc777_inv_item(&env->inventory, slot - 1000);
    return mc777_menu_slot_stack(&env->inventory, env->active, slot);
}

/* compares one slot code with the expected entries (absent means empty) */
static bool menus_a_compare(MenusAEnv *env, const MenusAScenario *scenario,
    int32_t slot)
{
    const McItemStack *actual = menus_a_lookup(env, slot);
    for (size_t i = 0; i < scenario->expected_count; i++) {
        if (scenario->expected[i].slot != slot) continue;
        McItemStack expected;
        if (actual == NULL || !menus_a_stack(&scenario->expected[i], &expected)) {
            return false;
        }
        const bool same = mc777_stack_matches(actual, &expected);
        mc777_stack_clear(&expected);
        return same;
    }
    return actual != NULL && mc777_stack_is_empty(actual);
}

/* runs one scenario; *skipped when the creative scenarios find
 * Player.isCreative (the physics LOCAL-PLAYER slot) still a stub */
static bool menus_a_run(const MenusAScenario *scenario, bool *skipped)
{
    MenusAEnv env;
    McError error;
    bool ok = menus_a_env_init(&env, scenario->creative);
    *skipped = false;
    if (ok && scenario->creative && strstr(scenario->name, "binding") != NULL
        && !mc777_player_is_creative(env.player)) {
        *skipped = true;               /* Player.isCreative is the physics slot's */
        menus_a_env_free(&env);
        return true;
    }
    if (ok) {
        if (scenario->menu_type == MC_MENU_INVENTORY) {
            env.active = &env.inventory.inventory_menu;
        } else if (scenario->menu_type == MC_MENU_HORSE) {
            env.active = &env.menu;
            ok = mc777_menu_open_mount(&env.inventory, env.active, 3,
                scenario->columns, 77, &error);
        } else {
            env.active = &env.menu;
            ok = mc777_menu_open(&env.inventory, env.active, 1,
                scenario->menu_type, &error);
        }
    }
    for (size_t i = 0; ok && i < scenario->setup_count; i++) {
        const MenusAStack *entry = &scenario->setup[i];
        McItemStack stack;
        ok = menus_a_stack(entry, &stack);
        if (ok && entry->slot == -1) {
            ok = mc777_menu_set_carried(env.active, &stack, &error);
        } else if (ok && entry->slot >= 1000) {
            ok = mc777_inv_set_item(&env.inventory, entry->slot - 1000, &stack,
                &error);
        } else if (ok) {
            ok = mc777_menu_slot_set(&env.inventory, env.active, entry->slot,
                &stack, &error);
        }
        mc777_stack_clear(&stack);
    }
    for (size_t i = 0; ok && i < scenario->click_count; i++) {
        const MenusAClick *click = &scenario->clicks[i];
        ok = click->input == -2
            ? mc777_menu_set_slot_state(&env.inventory, env.active, click->slot,
                click->button != 0, &error)
            : mc777_menu_clicked(&env.inventory, env.active, click->slot,
                click->button, click->input, &error);
    }
    for (int32_t slot = 0; ok && slot < env.active->slot_count; slot++) {
        ok = menus_a_compare(&env, scenario, slot);
        if (!ok) fprintf(stderr, "  %s: menu slot %d\n", scenario->name, slot);
    }
    if (ok && !menus_a_compare(&env, scenario, -1)) {
        fprintf(stderr, "  %s: carried\n", scenario->name);
        ok = false;
    }
    for (int32_t slot = 0; ok && slot < MC777_INV_SIZE; slot++) {
        ok = menus_a_compare(&env, scenario, 1000 + slot);
        if (!ok) fprintf(stderr, "  %s: inventory slot %d\n", scenario->name, slot);
    }
    menus_a_env_free(&env);
    return ok;
}

/* are the INVENTORY, HASH, ITEMDATA and MATH slots this test leans on implemented */
static bool menus_a_dependencies_live(void)
{
    McItemStack stone, shield, empty;
    McBytes value;
    McError error;
    MenusAEnv env;
    memset(&stone, 0, sizeof(stone));
    memset(&shield, 0, sizeof(shield));
    memset(&empty, 0, sizeof(empty));
    bool live = mc777_stack_set(&stone, 1, 5, NULL, 0U, &error)
        && !mc777_stack_is_empty(&stone) && mc777_stack_is_empty(&empty)
        && mc777_stack_max_size(&stone) == 64 && mc777_java_f2i(3.5F) == 3
        && mc777_stack_set(&shield, 1446, 1, NULL, 0U, &error)
        && mc777_stack_component(&shield, MC777_DC_EQUIPPABLE, &value);
    mc777_stack_clear(&stone);
    mc777_stack_clear(&shield);
    if (live && menus_a_env_init(&env, false)) {
        live = mc777_inv_tag_contains(&env.inventory, "minecraft:item",
                "minecraft:beacon_payment_items", menus_a_tag_beacon_payment_items[0])
            && mc777_inv_recipe_set_contains(&env.inventory,
                MC777_RECIPE_SET_FURNACE_INPUT, menus_a_set_furnace[0])
            && mc777_inv_item(&env.inventory, 40) != NULL;
        menus_a_env_free(&env);
    } else {
        live = false;
    }
    return live;
}

/* InventoryMenu, chest, dispenser, crafter, hopper, shulker, crafting, furnace, brewing, beacon and mount layouts */
static void menus_a_layout_checks(void)
{
    McInventory inventory;
    McLocalPlayer player;
    McError error;
    memset(&inventory, 0, sizeof(inventory));
    memset(&player, 0, sizeof(player));
    inventory.player = &player;
    for (size_t m = 0; m < sizeof(menus_a_layouts) / sizeof(menus_a_layouts[0]); m++) {
        const MenusALayout *layout = &menus_a_layouts[m];
        Mc777Menu menu;
        bool ok;
        memset(&menu, 0, sizeof(menu));
        if (layout->menu_type == MC_MENU_INVENTORY) {
            ok = mc777_menu_init_inventory(&inventory, &menu, &error)
                && menu.container_id == 0;
        } else if (layout->menu_type == MC_MENU_HORSE) {
            ok = mc777_menu_open_mount(&inventory, &menu, 4, layout->columns, 9,
                    &error)
                && menu.mount_entity_id == 9 && menu.mount_columns == layout->columns;
        } else {
            ok = mc777_menu_open(&inventory, &menu, 7, layout->menu_type, &error)
                && menu.container_id == 7;
        }
        ok = ok && menu.menu_type == layout->menu_type
            && menu.slot_count == layout->slot_count
            && menu.data_count == layout->data_count && menu.state_id == 0
            && menu.quickcraft_status == 0;
        for (int32_t i = 0; ok && i < layout->slot_count; i++) {
            const Mc777MenuSlot *slot = &menu.slots[i];
            ok = slot->kind == layout->slots[i].kind
                && slot->index == layout->slots[i].index
                && (slot->container == MC777_SLOT_CONTAINER_PLAYER)
                    == layout->slots[i].player;
            if (ok && !layout->slots[i].player) {
                const Mc777Container *container =
                    &menu.containers[slot->container - 1];
                ok = slot->index < container->size;
            }
        }
        check(ok, "menu layout (slot order, Slot classes, container slots, data slots)");
        mc777_menu_free(&menu);
    }
}

/* the containers behind the slots (Mojang constructor order) */
static void menus_a_container_checks(void)
{
    McInventory inventory;
    McLocalPlayer player;
    McError error;
    Mc777Menu menu;
    memset(&inventory, 0, sizeof(inventory));
    memset(&player, 0, sizeof(player));
    memset(&menu, 0, sizeof(menu));
    inventory.player = &player;
    /* InventoryMenu: craftSlots (2x2) is created before resultSlots */
    check(mc777_menu_init_inventory(&inventory, &menu, &error)
        && menu.slots[0].container == MC777_SLOT_CONTAINER_MENU_1
        && menu.slots[1].container == MC777_SLOT_CONTAINER_MENU_0
        && menu.containers[0].size == 4 && menu.containers[1].size == 1
        && menu.slots[5].equipment_slot == MC777_SLOT_HEAD
        && menu.slots[8].equipment_slot == MC777_SLOT_FEET,
        "InventoryMenu containers and armor slots");
    check(mc777_menu_open(&inventory, &menu, 3, MC_MENU_CRAFTER_3X3, &error)
        && menu.slots[0].container == MC777_SLOT_CONTAINER_MENU_0
        && menu.slots[45].container == MC777_SLOT_CONTAINER_MENU_1
        && menu.containers[0].size == 9 && menu.containers[1].size == 1,
        "CrafterMenu containers");
    check(mc777_menu_open_mount(&inventory, &menu, 3, 5, 12, &error)
        && menu.slots[0].container == MC777_SLOT_CONTAINER_MENU_0
        && menu.slots[0].equipment_slot == MC777_SLOT_SADDLE
        && menu.slots[1].container == MC777_SLOT_CONTAINER_MENU_1
        && menu.slots[1].equipment_slot == MC777_SLOT_BODY
        && menu.slots[2].container == MC777_SLOT_CONTAINER_MENU_2
        && menu.containers[2].size == 15,
        "HorseInventoryMenu containers");
    check(!mc777_menu_open_mount(&inventory, &menu, 3, 19, 12, &error)
        && !mc777_menu_open(&inventory, &menu, 3, MC777_MENU_TYPE_COUNT, &error),
        "menus that do not fit are refused");
    mc777_menu_free(&menu);
}

/* ContainerData, CrafterMenu.setSlotState, the click arguments and the empty clicks */
static void menus_a_data_checks(void)
{
    McInventory inventory;
    McLocalPlayer player;
    McError error;
    Mc777Menu menu;
    McItemStack empty;
    bool accepted = true;
    memset(&inventory, 0, sizeof(inventory));
    memset(&player, 0, sizeof(player));
    memset(&menu, 0, sizeof(menu));
    memset(&empty, 0, sizeof(empty));
    inventory.player = &player;
    check(mc777_menu_open(&inventory, &menu, 2, MC_MENU_CRAFTER_3X3, &error)
        && mc777_menu_set_slot_state(&inventory, &menu, 4, false, &error)
        && menu.data[4] == 1
        && !mc777_slot_may_place(&inventory, &menu, 4, &empty)
        && mc777_slot_may_place(&inventory, &menu, 3, &empty)
        && mc777_menu_set_slot_state(&inventory, &menu, 4, true, &error)
        && menu.data[4] == 0
        && !mc777_menu_set_slot_state(&inventory, &menu, 9, true, &error)
        && !mc777_slot_may_pickup(&inventory, &menu, 45),
        "CrafterMenu.setSlotState, CrafterSlot.mayPlace, NonInteractiveResultSlot");
    mc777_menu_set_data(&inventory, &menu, 9, 1);
    mc777_menu_set_data(&inventory, &menu, 10, 1);
    check(menu.data[9] == 1, "CrafterMenu powered data slot");
    check(mc777_menu_click_menu_button(&inventory, &menu, 0, &accepted, &error)
        && !accepted, "the A menus have no menu buttons");
    check(!mc777_menu_clicked(&inventory, &menu, 46, 0, MC777_INPUT_PICKUP, &error)
        && !mc777_menu_clicked(&inventory, &menu, 0, 0, 7, &error)
        && mc777_menu_clicked(&inventory, &menu, -1, 0, MC777_INPUT_PICKUP, &error)
        && mc777_menu_clicked(&inventory, &menu, -999, 0, MC777_INPUT_PICKUP, &error)
        && !mc777_menu_clicked(&inventory, &menu, -999, 0, MC777_INPUT_SWAP, &error),
        "AbstractContainerMenu.clicked arguments");
    check(mc777_menu_open(&inventory, &menu, 2, MC_MENU_FURNACE, &error)
        && menu.data_count == 4 && !mc777_slot_may_place(&inventory, &menu, 2, &empty),
        "FurnaceResultSlot.mayPlace");
    mc777_menu_set_data(&inventory, &menu, 3, 200);
    check(menu.data[3] == 200, "furnace data slot");
    mc777_menu_free(&menu);
}

/* org.apache.commons.lang3.math.Fraction as BundleContents uses it */
static void menus_a_fraction_checks(void)
{
    bool ok = true;
    const Mc777MaFraction one = mc777_ma_fraction(1, 1);
    const Mc777MaFraction f64 = mc777_ma_fraction(1, 64);
    const Mc777MaFraction f16 = mc777_ma_fraction(1, 16);
    const Mc777MaFraction values[] = {
        mc777_ma_fraction_add_sub(mc777_ma_fraction_zero(), f64, true, &ok),
        mc777_ma_fraction_mul(f64, mc777_ma_fraction(10, 1), &ok),
        mc777_ma_fraction_add_sub(f64, f16, true, &ok),
        mc777_ma_fraction_add_sub(f64, mc777_ma_fraction(1, 99), true, &ok),
        mc777_ma_fraction_add_sub(one, mc777_ma_fraction_mul(f64,
            mc777_ma_fraction(60, 1), &ok), false, &ok),
        mc777_ma_fraction_div(mc777_ma_fraction_add_sub(one, f16, false, &ok),
            f64, &ok),
        mc777_ma_fraction_add_sub(mc777_ma_fraction(1, 6), mc777_ma_fraction(1, 10),
            true, &ok),
        mc777_ma_fraction_add_sub(mc777_ma_fraction(3, 4), mc777_ma_fraction(1, 4),
            false, &ok),
        mc777_ma_fraction_div(mc777_ma_fraction(1, 3), mc777_ma_fraction(2, 7), &ok),
    };
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        ok = ok && values[i].num == menus_a_fractions[i][0]
            && values[i].den == menus_a_fractions[i][1];
    }
    check(ok, "Fraction arithmetic");
    bool overflow_ok = true;
    (void)mc777_ma_fraction_mul(mc777_ma_fraction(1, 65536),
        mc777_ma_fraction(1, 65537), &overflow_ok);
    check(overflow_ok == !MENUS_A_FRACTION_OVERFLOWS, "Fraction overflow");
}

/* the clicks of every scenario against the Mojang results */
static void menus_a_scenario_checks(void)
{
    const char *require = getenv("MC_MENUS_REQUIRE_INVENTORY");
    const bool required = require != NULL && strcmp(require, "1") == 0;
    const size_t total = sizeof(menus_a_scenarios) / sizeof(menus_a_scenarios[0]);
    size_t passed = 0, skipped = 0;
    if (!menus_a_dependencies_live()) {
        check(!required, "MENUS-A scenarios need the INVENTORY, HASH, ITEMDATA and MATH slots");
        printf("SKIP medium menus: %zu MENUS-A click scenarios (INVENTORY, HASH, ITEMDATA or MATH is a stub)\n",
            total);
        return;
    }
    for (size_t i = 0; i < total; i++) {
        bool skip = false;
        const bool ok = menus_a_run(&menus_a_scenarios[i], &skip);
        if (skip) {
            printf("SKIP medium menus scenario: %s (Player.isCreative is a stub)\n",
                menus_a_scenarios[i].name);
            check(!required, "MENUS-A creative scenarios need Player.isCreative");
            skipped++;
            continue;
        }
        if (!ok) fprintf(stderr, "FAIL medium menus scenario: %s\n", menus_a_scenarios[i].name);
        check(ok, "MENUS-A click scenario");
        if (ok) passed++;
    }
    printf("medium menus: %zu of %zu MENUS-A click scenarios passed (Mojang menu classes)\n",
        passed, total);
    if (skipped != 0) {
        printf("SKIP medium menus: %zu creative scenarios (Player.isCreative is a stub)\n",
            skipped);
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
    menus_a_layout_checks();
    menus_a_container_checks();
    menus_a_data_checks();
    menus_a_fraction_checks();
    menus_a_scenario_checks();
}

/* the workstation menu ids (tests/medium_menus_b_test.c runs those menus) */
static void menus_b_checks(void)
{
    check(MC_MENU_MERCHANT == 19 && MC_MENU_STONECUTTER == 24,
        "workstation menu registry ids");
}

int main(void)
{
    menus_a_checks();
    menus_b_checks();
    if (failures != 0) {
        fprintf(stderr, "FAIL medium menus (%d of %d checks)\n", failures, checks);
        return 1;
    }
    printf("PASS medium menus (%d checks)\n", checks);
    return 0;
}

#endif /* MC_MEDIUM_AVAILABLE */
