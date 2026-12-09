/* HIGH HUD tests: GUI scale and layout maths, item model resolution, slot
 * hit testing and the item display transforms, without a GPU. Includes
 * render.m with RENDER_NO_METAL (the pure C HUD region). Needs the Mojang
 * assets ($HIGH_ASSETS, ./assets or $MC_ASSETS) for the model tests and is
 * skipped without them. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high hud (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high hud: %s\n", what);
        failures++;
    }
}

static void check_int(int got, int want, const char *what)
{
    if (got != want) {
        fprintf(stderr, "FAIL high hud: %s: got %d want %d\n", what, got, want);
        failures++;
    }
}

static void check_near(float got, float want, float tol, const char *what)
{
    if (fabsf(got - want) > tol) {
        fprintf(stderr, "FAIL high hud: %s: got %.5f want %.5f\n", what, (double)got, (double)want);
        failures++;
    }
}

static void test_scale_and_layout(void)
{
    static const struct { int w, h, scale, gw, gh; } sizes[] = {
        {320, 240, 1, 320, 240}, {854, 480, 2, 427, 240}, {1280, 720, 3, 427, 240},
        {1920, 1080, 4, 480, 270}, {2560, 1440, 6, 427, 240}, {200, 100, 1, 200, 100},
        {3840, 2160, 9, 427, 240}
    };
    size_t i;

    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        int s = hud_gui_scale(sizes[i].w, sizes[i].h);
        int gw = hud_gui_dim(sizes[i].w, s), gh = hud_gui_dim(sizes[i].h, s);
        int x, y;
        HudBars b;

        check_int(s, sizes[i].scale, "gui scale");
        check_int(gw, sizes[i].gw, "gui width");
        check_int(gh, sizes[i].gh, "gui height");
        hud_hotbar_pos(gw, gh, &x, &y);
        check_int(x, gw / 2 - 91, "hotbar x");
        check_int(y, gh - 22, "hotbar y");
        hud_hotbar_item_pos(gw, gh, 0, &x, &y);
        check_int(x, gw / 2 - 88, "hotbar item 0 x");
        check_int(y, gh - 19, "hotbar item y");
        hud_hotbar_item_pos(gw, gh, 8, &x, &y);
        check_int(x, gw / 2 + 72, "hotbar item 8 x");
        hud_selection_pos(gw, gh, 3, &x, &y);
        check_int(x, gw / 2 - 92 + 60, "selection x");
        check_int(y, gh - 23, "selection y");
        b = hud_bars(gw, gh, 20.0f, 20.0f, 0.0f);
        check_int(b.rows, 1, "one heart row");
        hud_heart_pos(&b, 0, &x, &y);
        check_int(x, gw / 2 - 91, "first heart x");
        check_int(y, gh - 39, "heart y");
        hud_heart_pos(&b, 9, &x, &y);
        check_int(x, gw / 2 - 91 + 72, "last heart x");
        hud_food_pos(&b, 0, &x, &y);
        check_int(x, gw / 2 + 91 - 9, "first food x");
        hud_food_pos(&b, 9, &x, &y);
        check_int(x, gw / 2 + 91 - 81, "last food x");
        check_int(y, gh - 39, "food y");
        hud_armor_pos(&b, 0, &x, &y);
        check_int(y, gh - 49, "armor y with one heart row");
        hud_air_pos(&b, 0, &x, &y);
        check_int(y, gh - 49, "air y");
    }
    {
        /* 40 health plus 6 absorption: three rows of 8 pixel pitch */
        HudBars b = hud_bars(427, 240, 40.0f, 40.0f, 6.0f);
        int x, y;

        check_int(b.rows, 3, "three rows");
        check_int(b.row_height, 9, "row height");
        hud_heart_pos(&b, 25, &x, &y);
        check_int(y, 240 - 39 - 2 * 9, "heart row 2 y");
        check_int(b.armor_y, 240 - 39 - 2 * 9 - 10, "armor above the top row");
    }
    check_int(hud_armor_points("minecraft:diamond_chestplate"), 8, "diamond chestplate armor");
    check_int(hud_armor_points("minecraft:leather_boots"), 1, "leather boots armor");
    check_int(hud_armor_points("minecraft:stone"), 0, "stone armor");
}

static void test_screens(void)
{
    HudScreenLayout l;
    int s;

    check(hud_screen_layout(MC_MENU_INVENTORY, MC_INVENTORY_MENU_SIZE, &l), "inventory layout");
    check_int(l.nslots, 46, "inventory menu slots");
    hud_screen_place(&l, 427, 240);
    check_int(l.left, (427 - 176) / 2, "panel left");
    check_int(l.top, (240 - 166) / 2, "panel top");
    /* slot 36 is the first hotbar slot at (8, 142) */
    check_int(hud_screen_hit(&l, (float)(l.left + 8 + 4), (float)(l.top + 142 + 4)), 36, "hit hotbar 0");
    check_int(hud_screen_hit(&l, (float)(l.left + 8 + 18 * 8 + 15), (float)(l.top + 142 + 15)), 44, "hit hotbar 8");
    check_int(hud_screen_hit(&l, (float)(l.left + 9), (float)(l.top + 85)), 9, "hit main 0");
    check_int(hud_screen_hit(&l, (float)(l.left + 154 + 3), (float)(l.top + 28 + 3)), 0, "hit craft result");
    check_int(hud_screen_hit(&l, (float)(l.left + 77), (float)(l.top + 62)), 45, "hit offhand");
    check_int(hud_screen_hit(&l, (float)(l.left + 7), (float)(l.top + 142)), 36, "slot hit area is one pixel wider");
    check_int(hud_screen_hit(&l, (float)(l.left + 8 + 16), (float)(l.top + 142)), 36, "last pixel of the slot hit area");
    check_int(hud_screen_hit(&l, (float)(l.left + 8 + 17), (float)(l.top + 142)), 37, "next slot starts at +17");
    check_int(hud_screen_hit(&l, (float)(l.left + 8 + 17), (float)(l.top + 142 + 20)), -1, "between rows is no slot");
    check_int(hud_screen_hit(&l, (float)(l.left - 1), (float)(l.top + 5)), MC_SLOT_CLICKED_OUTSIDE, "outside left");
    check_int(hud_screen_hit(&l, (float)(l.left + 5), (float)(l.top + 166)), MC_SLOT_CLICKED_OUTSIDE, "outside below");
    for (s = MC_MENU_GENERIC_9X1; s <= MC_MENU_GENERIC_9X6; s++) {
        int rows = s + 1;

        check(hud_screen_layout(s, rows * 9 + 36, &l), "generic layout");
        check_int(l.nslots, rows * 9 + 36, "generic slots");
        check_int(l.h, 114 + rows * 18, "generic height");
        hud_screen_place(&l, 427, 240);
        /* the last hotbar slot of the chest is the menu's last slot */
        check_int(hud_screen_hit(&l, (float)(l.left + 8 + 18 * 8 + 4),
            (float)(l.top + 161 + (rows - 4) * 18 + 4)), rows * 9 + 35, "chest hotbar 8");
        check_int(hud_screen_hit(&l, (float)(l.left + 12), (float)(l.top + 22)), 0, "chest slot 0");
    }
    check(hud_screen_layout(MC_MENU_CRAFTING, 46, &l), "crafting layout");
    check_int(l.nslots, 46, "crafting slots");
    check(hud_screen_layout(MC_MENU_FURNACE, 39, &l), "furnace layout");
    check_int(l.nslots, 39, "furnace slots");
    check(!hud_screen_layout(MC_MENU_ANVIL, 39, &l), "anvil is not drawn");
}

static int find_assets_dir(char *out, size_t size)
{
    const char *candidates[3];
    int i;

    candidates[0] = getenv("HIGH_ASSETS");
    candidates[1] = "assets";
    candidates[2] = getenv("MC_ASSETS");
    for (i = 0; i < 3; i++) {
        char probe[1100];
        FILE *f;

        if (candidates[i] == NULL || candidates[i][0] == '\0') continue;
        snprintf(probe, sizeof(probe), "%s/reports/blocks.json", candidates[i]);
        f = fopen(probe, "rb");
        if (f != NULL) {
            fclose(f);
            snprintf(out, size, "%s", candidates[i]);
            return 1;
        }
    }
    return 0;
}

static int part_gen(const HItemMesh *m) { return m->np > 0 && m->part[0].nq > 0; }

static void test_items(HMesher *m)
{
    HItemMesh mesh;
    float p[3] = {1.0f, 1.0f, 1.0f}, o[3];
    char name[64];

    /* stone: a full cube from block/stone, six quads, the block display transforms */
    check(hud_item_mesh(m, "minecraft:stone", HC_GUI, &mesh), "stone resolves");
    check_int(mesh.np, 1, "stone has one part");
    check_int(mesh.part[0].nq, 6, "stone has six quads");
    check(mesh.part[0].disp[HD_GUI].present, "stone gui display");
    check_near(mesh.part[0].disp[HD_GUI].rot[0], 30.0f, 1e-6f, "stone gui rotation x");
    check_near(mesh.part[0].disp[HD_GUI].rot[1], 225.0f, 1e-6f, "stone gui rotation y");
    check_near(mesh.part[0].disp[HD_GUI].sc[0], 0.625f, 1e-6f, "stone gui scale");
    check(mesh.part[0].disp[HD_FP_RIGHT].present, "stone first person display");
    check_near(mesh.part[0].disp[HD_FP_RIGHT].sc[0], 0.40f, 1e-6f, "stone first person scale");
    check(!mesh.part[0].gui_front, "stone is side lit");
    hud_mesh_free(&mesh);

    /* grass block: tint index 0 carries the grass colormap colour */
    check(hud_item_mesh(m, "minecraft:grass_block", HC_GUI, &mesh), "grass block resolves");
    check(mesh.part[0].tint[0] != 0xFFFFFFU, "grass block has a grass tint");
    check((mesh.part[0].tint[0] >> 8 & 255U) > (mesh.part[0].tint[0] >> 16 & 255U), "grass tint is green");
    hud_mesh_free(&mesh);

    /* stairs: an elements model with more than one box */
    check(hud_item_mesh(m, "minecraft:oak_stairs", HC_GUI, &mesh), "oak stairs resolves");
    check(mesh.part[0].nq > 6, "oak stairs has more than one cube of quads");
    hud_mesh_free(&mesh);

    /* flat items: front, back and edge quads of layer0, front lit */
    {
        static const char *const flat[] = {"minecraft:diamond_pickaxe", "minecraft:apple", "minecraft:torch"};
        size_t i;

        for (i = 0; i < 3; i++) {
            snprintf(name, sizeof(name), "%s", flat[i]);
            check(hud_item_mesh(m, name, HC_GUI, &mesh), "flat item resolves");
            check(part_gen(&mesh), "flat item has quads");
            check(mesh.part[0].gui_front, "flat item is front lit");
            check(mesh.part[0].nq > 2, "flat item has edge quads");
            /* the display transform of builtin/generated: fp right hand */
            check(mesh.part[0].disp[HD_FP_RIGHT].present, "flat item first person display");
            check_near(mesh.part[0].disp[HD_FP_RIGHT].sc[0], 0.68f, 1e-6f, "generated first person scale");
            check_near(mesh.part[0].disp[HD_FP_RIGHT].rot[1], -90.0f, 1e-6f, "generated fp rotation y");
            hud_mesh_free(&mesh);
        }
    }
    check(!hud_item_mesh(m, "minecraft:not_an_item", HC_GUI, &mesh), "unknown item does not resolve");

    /* the display transform: stone gui [30,225,0] scale 0.625 sends the corner (1,1,1) to a fixed point */
    check(hud_item_mesh(m, "minecraft:stone", HC_GUI, &mesh), "stone again");
    hud_display_point(&mesh.part[0].disp[HD_GUI], p, o);
    /* (0.5,0.5,0.5)*0.625 rotated: y then x. Expected from the closed form */
    {
        const float a = 0.3125f, c225 = cosf(225.0f * 3.14159265358979f / 180.0f);
        const float s225 = sinf(225.0f * 3.14159265358979f / 180.0f);
        const float c30 = cosf(30.0f * 3.14159265358979f / 180.0f), s30 = sinf(30.0f * 3.14159265358979f / 180.0f);
        float x1 = a * c225 + a * s225, z1 = -a * s225 + a * c225;
        float y2 = a * c30 - z1 * s30, z2 = a * s30 + z1 * c30;

        check_near(o[0], x1, 1e-5f, "display point x");
        check_near(o[1], y2, 1e-5f, "display point y");
        check_near(o[2], z2, 1e-5f, "display point z");
    }
    hud_mesh_free(&mesh);
}

static void test_draw(HMesher *m)
{
    HudBatch b, c;
    HudFrame f;
    HudResult r;

    memset(&b, 0, sizeof(b));
    memset(&c, 0, sizeof(c));
    hud_mesher = m;
    hud_batch = &b;
    hud_font_init();
    check(hud_font_ready, "font loads");
    check_int(hud_text_width("Hello"), 24, "text width of Hello (glyph widths + 1)");
    check_int(hud_glyph_advance(' '), 4, "space advance");
    check_int(hud_glyph_advance('i'), 2, "i advance");
    check_int(hud_glyph_advance('W'), 6, "W advance");
    hud_draw_text(10, 10, "Hi", 0xFFFFFFFFU, 1);
    check(b.n == 4U * 2U * 2U, "text with shadow emits 2 quads per glyph");
    hud_batch = NULL;
    free(b.v);
    memset(&b, 0, sizeof(b));
    memset(&f, 0, sizeof(f));
    f.w = 640; f.h = 480;
    f.inv = NULL;
    f.show_hud = 1;
    hud_build(m, &b, &c, &f, &r);
    check_int(r.scale, 2, "build scale");
    free(b.v);
    free(c.v);
}


/* ---- first person hands against the Mojang oracle (tests/fixtures/hands/hands.txt) ---- */

typedef struct {
    const char *name;
    int main_item, off_item;     /* 0 empty; else a code of ITEMS below */
    int left;                    /* the main arm is the left one */
    float partial, attack;
    int attack_hand;
    float h[2], oh[2];
    float vx, vy, bx, by;
    int using_item, use_hand, remaining, dur[2], charge[2];
    int spin;
} HandScenario;

enum { I_NONE, I_SWORD, I_APPLE, I_POTION, I_BREAD, I_STONE, I_BOW, I_SHIELD, I_TRIDENT, I_BRUSH,
    I_BUNDLE, I_CROSSBOW, I_TORCH };
static const int ITEM_ANIM[] = {HUA_NONE, HUA_NONE, HUA_EAT, HUA_DRINK, HUA_EAT, HUA_NONE, HUA_BOW,
    HUA_BLOCK, HUA_TRIDENT, HUA_BRUSH, HUA_BUNDLE, HUA_CROSSBOW, HUA_NONE};

#define A1 {1, 1}
static const HandScenario HAND_SCENARIOS[] = {
    {"arm_a0.0_h1.0", 0, 0, 0, 0.5f, 0.0f, 0, {0, 1}, {0, 1}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"arm_a0.0_h0.5", 0, 0, 0, 0.5f, 0.0f, 0, {0.5f, 1}, {0.5f, 1}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"arm_a0.3_h1.0", 0, 0, 0, 0.5f, 0.3f, 0, {0, 1}, {0, 1}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"arm_a0.3_h0.5", 0, 0, 0, 0.5f, 0.3f, 0, {0.5f, 1}, {0.5f, 1}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"arm_a0.7_h1.0", 0, 0, 0, 0.5f, 0.7f, 0, {0, 1}, {0, 1}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"arm_a0.7_h0.5", 0, 0, 0, 0.5f, 0.7f, 0, {0.5f, 1}, {0.5f, 1}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"sword_a0.0", I_SWORD, 0, 0, 0, 0.0f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"sword_a0.25", I_SWORD, 0, 0, 0, 0.25f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"sword_a0.6", I_SWORD, 0, 0, 0, 0.6f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"sword_a0.95", I_SWORD, 0, 0, 0, 0.95f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"sword_equip", I_SWORD, 0, 0, 0.5f, 0.0f, 0, {0.6f, 1}, {0.2f, 1}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"sword_offshield", I_SWORD, I_SHIELD, 0, 0.25f, 0.0f, 0, {1, 0.75f}, {1, 0.5f}, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"sword_left", I_SWORD, 0, 1, 0, 0.4f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"swing_off", I_SWORD, I_TORCH, 0, 0, 0.4f, 1, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"bob", I_APPLE, 0, 0, 0, 0.0f, 0, A1, A1, 30, -50, 25, -40, 0, 0, 0, {0}, {0}, 0},
    {"eat_r30", I_APPLE, 0, 0, 0.3f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 30, {32, 0}, {0}, 0},
    {"eat_r20", I_APPLE, 0, 0, 0.3f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 20, {32, 0}, {0}, 0},
    {"eat_r8", I_APPLE, 0, 0, 0.3f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 8, {32, 0}, {0}, 0},
    {"eat_r2", I_APPLE, 0, 0, 0.3f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 2, {32, 0}, {0}, 0},
    {"drink_left", I_POTION, 0, 1, 0.6f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 10, {32, 0}, {0}, 0},
    {"eat_off", I_STONE, I_BREAD, 0, 0.1f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 1, 15, {0, 32}, {0}, 0},
    {"bow_r71990", I_BOW, 0, 0, 0.4f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 71990, {72000, 0}, {0}, 0},
    {"bow_r71980", I_BOW, 0, 0, 0.4f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 71980, {72000, 0}, {0}, 0},
    {"bow_r71960", I_BOW, 0, 0, 0.4f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 71960, {72000, 0}, {0}, 0},
    {"bow_r71930", I_BOW, 0, 0, 0.4f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 71930, {72000, 0}, {0}, 0},
    {"bow_idle", I_BOW, 0, 0, 0, 0.0f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"shield_block", I_SHIELD, 0, 0, 0, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 72000, {72000, 0}, {0}, 0},
    {"trident_r", I_TRIDENT, 0, 0, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 71985, {72000, 0}, {0}, 0},
    {"brush_r200", I_BRUSH, 0, 0, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 200, {200, 0}, {0}, 0},
    {"brush_r195", I_BRUSH, 0, 0, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 195, {200, 0}, {0}, 0},
    {"brush_r191", I_BRUSH, 0, 0, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 191, {200, 0}, {0}, 0},
    {"brush_left", I_BRUSH, 0, 1, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 195, {200, 0}, {0}, 0},
    {"bundle_use", I_BUNDLE, 0, 0, 0, 0.3f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 5, {200, 0}, {0}, 0},
    {"crossbow_idle", I_CROSSBOW, 0, 0, 0, 0.0f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"crossbow_swing", I_CROSSBOW, 0, 0, 0, 0.5f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0},
    {"crossbow_load_r24", I_CROSSBOW, 0, 0, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 24, {25, 0}, {25, 0}, 0},
    {"crossbow_load_r15", I_CROSSBOW, 0, 0, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 15, {25, 0}, {25, 0}, 0},
    {"crossbow_load_r5", I_CROSSBOW, 0, 0, 0.5f, 0.0f, 0, A1, A1, 0, 0, 0, 0, 1, 0, 5, {25, 0}, {25, 0}, 0},
    {"spin", I_TRIDENT, 0, 0, 0, 0.0f, 0, A1, A1, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 1},
};

static void hand_input(const HandScenario *sc, HHandIn *in)
{
    int hand;

    memset(in, 0, sizeof(*in));
    in->right_main = !sc->left;
    in->partial = sc->partial;
    in->attack = sc->attack;
    in->attack_hand = sc->attack_hand;
    in->view_x = sc->vx; in->view_y = sc->vy; in->x_bob = sc->bx; in->y_bob = sc->by;
    in->using_item = sc->using_item;
    in->use_hand = sc->use_hand;
    in->use_remaining = sc->remaining;
    in->spin = sc->spin;
    for (hand = 0; hand < 2; hand++) {
        int item = hand == 0 ? sc->main_item : sc->off_item;

        in->h[hand] = sc->h[hand]; in->oh[hand] = sc->oh[hand];
        in->swap_scale[hand] = 1.0f;
        in->use_dur[hand] = sc->dur[hand];
        in->charge_dur[hand] = sc->charge[hand];
        in->sel[hand] = 1;
        in->kind[hand] = item == I_NONE ? HK_EMPTY : (item == I_CROSSBOW ? HK_CROSSBOW : HK_ITEM);
        in->anim[hand] = ITEM_ANIM[item];
        in->shield[hand] = item == I_SHIELD;
    }
}

static void test_hands(void)
{
    FILE *fp = fopen("tests/fixtures/hands/hands.txt", "r");
    char line[2048];
    int compared = 0;

    if (fp == NULL) {
        puts("SKIP high hands (tests/fixtures/hands/hands.txt not found)");
        return;
    }
    while (fgets(line, sizeof(line), fp) != NULL) {
        char name[64], hand[8], *rest;
        float want[16], got;
        size_t i;
        const HandScenario *sc = NULL;
        HHandIn in;
        HMat pose;
        int is_arm, k, n;
        char msg[160];

        if (line[0] == '#') continue;
        if (sscanf(line, "%63s %7s%n", name, hand, &n) != 2) continue;
        rest = line + n;
        for (k = 0; k < 16; k++) {
            char *end;

            want[k] = strtof(rest, &end);
            rest = end;
        }
        for (i = 0; i < sizeof(HAND_SCENARIOS) / sizeof(HAND_SCENARIOS[0]); i++) {
            if (strcmp(HAND_SCENARIOS[i].name, name) == 0) sc = &HAND_SCENARIOS[i];
        }
        snprintf(msg, sizeof(msg), "hands scenario %s is in the test table", name);
        check(sc != NULL, msg);
        if (sc == NULL) continue;
        hand_input(sc, &in);
        check(hh_hand_pose(&in, strcmp(hand, "off") == 0, &pose, &is_arm) != 0, "hand is drawn");
        /* the oracle records the pose after ItemTransform.apply: translate(-0.5) for an item
         * without a display transform; the HUD applies the display transform per vertex */
        if (!is_arm) hm_translate(&pose, -0.5f, -0.5f, -0.5f);
        for (k = 0; k < 16; k++) {
            got = pose.m[k];
            snprintf(msg, sizeof(msg), "hands %s %s m[%d]", name, hand, k);
            check_near(got, want[k], 2e-4f, msg);
        }
        compared++;
    }
    fclose(fp);
    check(compared >= 40, "hands: the oracle fixture was compared");
    /* SwingState / equip animation: the equip height climbs 0.4 per tick to the swap scale */
    {
        HHands st;
        HHandsTick t;
        int i;

        memset(&st, 0, sizeof(st));
        memset(&t, 0, sizeof(t));
        st.swing_seen = -1;
        t.item[0] = 5; t.swap_scale = 1.0f;
        hh_tick(&st, &t);
        check_near(st.h[0], 0.0f, 1e-6f, "hands: a new item starts lowered");
        check_int(st.vis[0], 5, "hands: the lowered hand shows the new item");
        for (i = 0; i < 3; i++) hh_tick(&st, &t);
        check_near(st.h[0], 1.0f, 1e-6f, "hands: the equip animation ends at 1");
        t.swing_count = 1;
        hh_tick(&st, &t);
        check_int(st.sw_active, 1, "hands: a swing starts");
        check_near(hh_swing_value(&st, 0.0f), 0.0f, 1e-6f, "hands: swing animation at tick 0");
        hh_tick(&st, &t);
        check_near(hh_swing_value(&st, 1.0f), 1.0f / 6.0f, 1e-6f, "hands: swing animation at tick 1");
    }
}

int main(void)
{
    char assets[1100], path[1200];
    HBlocks *blocks;
    HMesher *m;

    test_scale_and_layout();
    test_screens();
    test_hands();
    if (!find_assets_dir(assets, sizeof(assets))) {
        puts("SKIP high hud model tests (no assets: set HIGH_ASSETS or MC_ASSETS)");
    } else {
        snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
        blocks = hb_load(path);
        check(blocks != NULL, "blocks.json loads");
        m = blocks != NULL ? hm_create(assets, blocks) : NULL;
        check(m != NULL, "mesher");
        if (m != NULL) {
            test_items(m);
            test_draw(m);
            hm_destroy(m);
        }
        if (blocks != NULL) hb_free(blocks);
    }
    if (failures != 0) {
        fprintf(stderr, "%d high hud checks failed\n", failures);
        return 1;
    }
    puts("high hud tests passed");
    return 0;
}

#endif
