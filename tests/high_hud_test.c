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
}

static void test_armor_attribute(void)
{
    McError error;
    McWorld *world = mc_world_create(-64, 384, &error);
    McLocalPlayer *player = world ? mc_local_player_create(world, &error) : NULL;
    McPlayerVitals v;
    check(player != NULL, "HUD player");
    if (player) {
        mc_local_player_vitals(player, &v);
        check_int(v.armor, 0, "no armor until the server grants it");
        uint8_t bytes[64];
        McPacket packet;
        mc_packet_init(&packet, bytes, sizeof(bytes));
        check(mc_packet_varint(&packet, 0) && mc_packet_varint(&packet, 1)
            && mc_packet_varint(&packet, 1) && mc_packet_double(&packet, 2.9)
            && mc_packet_varint(&packet, 1) && mc_packet_string(&packet, "test:gear")
            && mc_packet_double(&packet, 5.0) && mc_packet_u8(&packet, 0)
            && mc_local_player_apply_packet(player, 134, bytes, packet.length, &error),
            "apply an armor update with a modifier");
        mc_local_player_vitals(player, &v);
        check_int(v.armor, 7, "armor rounds down as in LivingEntity");
        check(mc_local_player_set_attribute_base(player, "minecraft:armor", 32.0), "armor overflow");
        mc_local_player_vitals(player, &v);
        check_int(v.armor, 30, "armor range");
        mc_local_player_destroy(player);
    }
    if (world) mc_world_destroy(world);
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

    check(hud_item_mesh(m, "minecraft:iron_sword", HC_FP_RIGHT, &mesh), "iron sword resolves");
    if (mesh.np && mesh.part[0].nq >= 2) {
        const Quad *front = &mesh.part[0].q[0], *back = &mesh.part[0].q[1];
        for (int k = 0; k < 4; k++) {
            int opposite = 3-k;
            check(front->p[k][0] == back->p[opposite][0] && front->p[k][1] == back->p[opposite][1]
                && front->uv[k][0] == back->uv[opposite][0] && front->uv[k][1] == back->uv[opposite][1],
                "sword front and back put the blade on the same diagonal");
        }
    }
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

/* 26.3 beds are composite items. The foot translates by one block, and
 * the straw model rotates both parts around its own origin before translating. */
static void test_beds(HMesher *m)
{
    const char *names[] = {"red_bed", "blue_bed", "straw_bed"};
    const int contexts[] = {HC_GUI, HC_FP_RIGHT, HC_GROUND};
    for (size_t i = 0; i < 3; i++) for (size_t c = 0; c < 3; c++) {
        HItemMesh mesh;
        check(hud_item_mesh(m, names[i], contexts[c], &mesh), "bed model resolves");
        check_int(mesh.np, 2, "bed has a head and foot");
        for (int j = 0; j < mesh.np; j++) {
            float lo = INFINITY, hi = -INFINITY;
            for (int q = 0; q < mesh.part[j].nq; q++) for (int k = 0; k < 4; k++) {
                float z = mesh.part[j].q[q].p[k][2];
                lo = fminf(lo, z);
                hi = fmaxf(hi, z);
            }
            check_near(lo, (float)j, 1e-5f, "near end of bed part");
            /* The straw foot has a three-pixel fringe beyond its base. */
            float end = (i == 2 && j == 1) ? 2.1875f : (float)j + 1.0f;
            check_near(hi, end, 1e-5f, "far end of bed part");
        }
        hud_mesh_free(&mesh);
    }
}

static void test_tooltips(HMesher *m)
{
    unsigned char patch[] = {3,0, HUD_LORE,3,
        8,0,1,'A', 8,0,0,
        10,8,0,4,'t','e','x','t',0,1,'B', 1,0,6,'i','t','a','l','i','c',0, 0,
        HUD_ITEM_NAME,8,0,1,'I', HUD_CUSTOM_NAME,8,0,1,'C',
        HUD_TOOLTIP_DISPLAY,0,1,HUD_LORE};
    McItemStack st = {.item_id = 1, .count = 1, .components = patch, .components_size = sizeof(patch)-4U};
    HcLines lines;
    hud_mesher = m;
    hud_tooltip_lines(&st, 300, &lines);
    check_int(lines.n, 4, "name and three lore lines");
    if (lines.n == 4) {
        check(lines.line[0].s && strcmp(lines.line[0].s, "C") == 0, "custom name wins over item name");
        check(lines.line[1].s && !strcmp(lines.line[1].s,"A") && lines.line[1].sp[0].color == HC_COLORS[5]
            && (lines.line[1].sp[0].fl & HC_ITALIC), "default lore style");
        check_int(lines.line[2].len, 0, "blank lore line retained");
        check(lines.line[3].s && !strcmp(lines.line[3].s,"B") && !(lines.line[3].sp[0].fl & HC_ITALIC),
            "explicit non-italic lore");
    }
    hc_lines_free(&lines);
    patch[0] = 4;
    st.components_size = sizeof(patch);
    hud_tooltip_lines(&st, 300, &lines);
    check_int(lines.n, 1, "server can hide just the lore");
    hc_lines_free(&lines);
    patch[sizeof(patch)-3] = 1;
    hud_tooltip_lines(&st, 300, &lines);
    check_int(lines.n, 0, "server can hide the entire tooltip");
    hc_lines_free(&lines);
    st.components = NULL; st.components_size = 0;
    hud_tooltip_lines(&st, 300, &lines);
    check(lines.n == 1 && lines.line[0].s && strcmp(lines.line[0].s,"Stone") == 0, "default translated name");
    hc_lines_free(&lines);
}

static void apply_label_data(HWorldLabel *label, const uint8_t *data, size_t size)
{
    int32_t eid;
    McEntityMetadataIterator it;
    McEntityMetadataEntry entry;
    if (!high_metadata(data, size, &eid, &it)) { check(false, "label packet decoded"); return; }
    while (mc_entity_metadata_iterator_next(&it, &entry)) hl_metadata(label, &entry);
}

static int batch_has_color(const HudBatch *batch, unsigned r, unsigned g, unsigned b)
{
    for (size_t i = 0; i < batch->n; i++) {
        const HudVert *v = &batch->v[i];
        if (v->r == r && v->g == g && v->b == b && v->a == 255) return 1;
    }
    return 0;
}

static void test_nested_display_text(void)
{
    unsigned char data[2048];
    McPacket packet;
    mc_packet_init(&packet, data, sizeof(data));
    mc_packet_varint(&packet, 7);
    mc_packet_u8(&packet, 23);
    mc_packet_varint(&packet, 5);
    mc_packet_u8(&packet, MC_NBT_COMPOUND);
    /* Each text component owns one child through its extra list. */
    const unsigned char extra[] = {MC_NBT_STRING, 0,4,'t','e','x','t', 0,0,
        MC_NBT_LIST, 0,5,'e','x','t','r','a', MC_NBT_COMPOUND, 0,0,0,1};
    for (size_t i = 0; i < 80; i++) mc_packet_bytes(&packet, extra, sizeof(extra));
    const unsigned char text[] = {MC_NBT_STRING, 0,4,'t','e','x','t', 0,2,'O','K'};
    mc_packet_bytes(&packet, text, sizeof(text));
    for (size_t i = 0; i <= 80; i++) mc_packet_u8(&packet, MC_NBT_END);
    mc_packet_u8(&packet, 24);
    mc_packet_varint(&packet, 1);
    mc_packet_varint(&packet, 42);
    mc_packet_u8(&packet, 255);
    HWorldLabel label;
    hl_init(&label, HM_ET_TEXT_DISPLAY);
    apply_label_data(&label, data, packet.length);
    check(label.text.s && !strcmp(label.text.s, "OK") && label.line_width == 42,
        "packet 101 renders nested text and consumes the following metadata");
    hl_free(&label);
}

static void test_profile_and_bow(HMesher *m)
{
    const char *hash = "1234567890abcdef1234567890abcdef1234567890abcdef1234567890abcdef";
    char json[192], decoded[65] = "";
    snprintf(json, sizeof(json), "{\"textures\":{\"SKIN\":{\"url\":\"http://textures.minecraft.net/texture/%s\"}}}", hash);
    char *property = hm_b64_encode((const uint8_t *)json, strlen(json));
    for (int full = 0; property && full <= 1; full++) {
        uint8_t buffer[512];
        McPacket p;
        mc_packet_init(&p, buffer, sizeof(buffer));
        mc_packet_bool(&p, full != 0);
        if (full) { McUuid uuid = {{0}}; mc_packet_uuid(&p, &uuid); mc_packet_string(&p, "head"); }
        else { mc_packet_bool(&p, false); mc_packet_bool(&p, false); }
        mc_packet_varint(&p, 1); mc_packet_string(&p, "textures"); mc_packet_string(&p, property);
        mc_packet_bool(&p, false);
        for (int i = 0; i < 4; i++) mc_packet_bool(&p, false);
        check(hud_profile_skin((McBytes){p.data, p.length}, decoded) && !strcmp(decoded, hash), "head texture property in full and partial profiles");
    }
    free(property);
    HItemMesh head = {0};
    Sprite skin = *get_sprite(m, "entity/player/wide/alex");
    check(hud_item_mesh_variant(m, "minecraft:player_head", HC_GUI, &skin, -1, 0, &head), "custom player head");
    if (head.np) {
        const Quad *q = head.part[0].q;
        check(head.part[0].nq == 12, "head and outer skin layer");
        check_near(q[3].p[0][1], 0, 1e-5f, "head sits in its GUI slot");
        check_near(q[3].uv[0][0], skin.u0+(skin.u1-skin.u0)*0.125f, 1e-6f, "front face uses custom skin");
    }
    hud_mesh_free(&head);
    const int ticks[] = {-1, 0, 12, 13, 17, 18, 30};
    const char *textures[] = {"bow", "bow_pulling_0", "bow_pulling_0", "bow_pulling_1",
        "bow_pulling_1", "bow_pulling_2", "bow_pulling_2"};
    for (size_t i = 0; i < sizeof(ticks)/sizeof(*ticks); i++) {
        HItemRes res;
        char path[64];
        snprintf(path, sizeof(path), "item/%s", textures[i]);
        for (int ctx = HC_FP_RIGHT; ctx <= HC_TP_LEFT; ctx++)
            check(hud_resolve_item(m, "minecraft:bow", ctx, ticks[i], 0, &res)
                && res.n == 1 && res.model[0] == model_get(m, path, 0), "bow selects the matching draw stage");
    }
    const char *models[] = {"crossbow_pulling_0", "crossbow_pulling_1", "crossbow_pulling_2",
        "crossbow_arrow", "crossbow_firework"};
    const int progress[] = {0, 15, 25, -1, -1};
    for (int i = 0; i < 5; i++) {
        HItemRes res;
        char path[64];
        snprintf(path, sizeof(path), "item/%s", models[i]);
        check(hud_resolve_item(m, "minecraft:crossbow", HC_TP_LEFT, progress[i], i < 3 ? 0 : i - 2, &res)
            && res.n == 1 && res.model[0] == model_get(m, path, 0), "crossbow draw stage and loaded model");
    }
    HItemMesh special;
    check(hud_item_mesh(m, "minecraft:spyglass", HC_HEAD, &special) && special.np == 1 &&
        special.part[0].disp[HD_HEAD].present && special.part[0].disp[HD_HEAD].rot[0] == 90.0f,
        "spyglass uses the head display transform at the eye");
    hud_mesh_free(&special);
    check(hud_item_mesh_variant(m, "minecraft:shield", HC_TP_LEFT, NULL, 1, 0, &special) &&
        special.np == 1 && special.part[0].nq == 12, "shield model in the off hand");
    hud_mesh_free(&special);
    check(hud_item_mesh_variant(m, "minecraft:trident", HC_TP_RIGHT, NULL, 1, 0, &special) &&
        special.np == 1 && special.part[0].nq == 30, "special item in the main hand");
    hud_mesh_free(&special);
}

static void test_boss_title(HMesher *m)
{
    /* A red A followed by a custom RGB B. */
    const unsigned char title[] = {10, 8,0,4,'t','e','x','t',0,1,'A',
        8,0,5,'c','o','l','o','r',0,3,'r','e','d',
        9,0,5,'e','x','t','r','a',10,0,0,0,1,
        8,0,4,'t','e','x','t',0,1,'B',8,0,5,'c','o','l','o','r',0,7,'#','1','2','3','4','5','6',0,0};
    unsigned char add[17 + sizeof(title) + 7] = {0};
    unsigned char rename[] = { [16] = 3, 8,0,4,0xc2,0xa7,'a','C' };
    McError error = {0};
    McClientState *state = mc_client_state_create(&error);
    HudBatch batch = {0};
    memcpy(add + 17, title, sizeof(title));
    check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 9, add, sizeof(add), &error), "boss add");
    memset(add, 0, sizeof(add)); /* the packet buffer is transient */
    hud_mesher = m;
    hud_batch = &batch;
    hud_draw_boss_bars(state, 320, 180, 1);
    check(batch_has_color(&batch, 255, 85, 85) && batch_has_color(&batch, 18, 52, 86), "both boss title colors are drawn");
    check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 9, rename, sizeof(rename), &error), "boss rename");
    check(!mc_client_state_apply_packet(state, MC_STATE_PLAY, 9, rename, sizeof(rename)-1, &error), "reject incomplete rename");
    batch.n = 0;
    hud_draw_boss_bars(state, 320, 180, 1);
    check(batch_has_color(&batch, 85, 255, 85) && !batch_has_color(&batch, 18, 52, 86), "renamed title uses its legacy color");
    hud_batch = NULL;
    free(batch.v);
    mc_client_state_destroy(state);
}

/* A parent switches font, a child resets it. All span strings must outlive
 * the packet and survive slicing into individual lines. */
static void test_named_hud_font(HMesher *m)
{
    const unsigned char nbt[] = {
        10, 8,0,4,'t','e','x','t',0,1,'A',
        8,0,4,'f','o','n','t',0,13,'m','i','n','e','c','r','a','f','t',':','a','l','t',
        9,0,5,'e','x','t','r','a',10,0,0,0,2,
        8,0,4,'t','e','x','t',0,1,'B',0,
        8,0,4,'t','e','x','t',0,1,'C',
        8,0,4,'f','o','n','t',0,17,'m','i','n','e','c','r','a','f','t',':','d','e','f','a','u','l','t',0,0
    };
    hud_mesher = m;
    HcText line = {0}, sliced = {0};
    check(hc_component_decode(nbt, sizeof(nbt), &line, NULL), "decode independent and inherited HUD fonts");
    hc_text_sub(&line, 1, 3, 0, &sliced);
    hc_text_free(&line);
    check(sliced.nsp == 2 && sliced.sp[0].font && !strcmp(sliced.sp[0].font, "minecraft:alt") &&
        sliced.sp[1].font && !strcmp(sliced.sp[1].font, "minecraft:default"), "copied HUD text owns its font ids");
    int expected = (int)ceilf(hf_get(hf_font("minecraft:alt"), 'B')->advance + hf_get(hf_cur(), 'C')->advance);
    check_int(hc_text_width(&sliced), expected, "measure each span in its own font");
    hc_text_free(&sliced);
}

static void test_title_overlay(HMesher *m)
{
    McTitleState timer = {.title = "A", .ticks_left = 100, .fade_in = 10, .stay = 70, .fade_out = 20};
    check(hc_title_alpha(&timer, 0) == 0, "title starts transparent");
    timer.ticks_left = 96;
    check(hc_title_alpha(&timer, 0.5f) == 114, "title fades in between ticks");
    timer.ticks_left = 90;
    check(hc_title_alpha(&timer, 0.5f) == 255, "title stays opaque");
    timer.ticks_left = 20;
    check(hc_title_alpha(&timer, 0.5f) == 248, "title fades out between ticks");
    timer.ticks_left = 0;
    check(hc_title_alpha(&timer, 0) == 0, "expired title disappears");

    HcText title, subtitle;
    hc_text_plain_set(&title, "§cA", hc_style_none());
    hc_text_plain_set(&subtitle, "§aB", hc_style_none());
    HcView view = {.title = &title, .subtitle = &subtitle, .title_alpha = 255};
    HudBatch batch = {0};
    hud_mesher = m;
    hud_batch = &batch;
    hc_draw_all(&view, 320, 180);
    check(batch_has_color(&batch, 255, 85, 85) && batch_has_color(&batch, 85, 255, 85),
        "both styled title lines are drawn");
    HudBatch unscaled = {0};
    hud_batch = &unscaled;
    hc_draw_text(-hc_text_width(&title) / 2, -10, &title, 255, 1);
    size_t title_vertices = unscaled.n;
    hc_draw_text(-hc_text_width(&subtitle) / 2, 5, &subtitle, 255, 1);
    check(batch.n == unscaled.n && title_vertices > 0, "title and subtitle glyphs at default background");
    for (size_t i = 0; i < unscaled.n && i < batch.n; i++) {
        float scale = i < title_vertices ? 4.0f : 2.0f;
        check_near(batch.v[i].x, 160.0f + scale * unscaled.v[i].x, 0.001f, "centered title glyph x");
        check_near(batch.v[i].y, 90.0f + scale * unscaled.v[i].y, 0.001f, "scaled title glyph y");
    }
    HcText advent;
    hc_text_plain_set(&advent, "§c§lCALENDARIO DELL’AVVENTO", hc_style_none());
    hud_batch = &batch;
    batch.n = 0;
    int gw = hud_gui_dim(3456, 7);
    hc_title_line(&advent, 255, 4, -10, gw, hud_gui_dim(1910, 7));
    check(batch.n > 0, "Prison title produces geometry");
    for (size_t i = 0; i < batch.n; i++)
        check(batch.v[i].x >= 0 && batch.v[i].x < (float)gw, "long title fits Retina window");
    hc_text_free(&advent);
    free(unscaled.v);
    hud_batch = &batch;
    batch.n = 0;
    view.title_alpha = 0;
    hc_draw_all(&view, 320, 180);
    check(batch.n == 0, "cleared title has no remaining geometry");
    free(batch.v);
    hud_batch = NULL;
    hc_text_free(&title);
    hc_text_free(&subtitle);
}

static void test_world_labels(HMesher *m)
{
    HWorldLabel label;
    McEntityState es = {.height = 1.975f};
    const uint8_t display[] = {7, 23,5,8,0,3,'A',' ', 'B', 15,0,3, 24,1,8,
        11,39,0,0,0,0, 0x3f,0x80,0,0, 0,0,0,0, 27,0,2, 0xff};
    const uint8_t name[] = {7, 2,6,1,8,0,2,'H','i', 3,8,1, 15,0,16, 0xff};
    const uint8_t clear_name[] = {7, 2,6,0, 0xff};
    const float pos[3] = {0,0,4};
    HudVert verts[128];
    hud_mesher = m;
    hl_init(&label, HM_ET_TEXT_DISPLAY);
    apply_label_data(&label, display, sizeof(display));
    check(label.text.s && !strcmp(label.text.s, "A B") && label.flags == 2, "text and see-through update together");
    check_near(label.transform.translation[1], 1, 1e-6f, "display translation");
    hl_bake(&label);
    size_t n = hl_vertices(&label, &es, pos, 0, 0, verts, 128);
    check(n == 12, "display background and two wrapped glyphs");
    if (n == 12) {
        check_near(verts[4].y - verts[8].y, 0.25f, 1e-5f, "display wrapped lines ten font pixels apart");
        check(verts[6].x < verts[4].x, "center billboard faces the viewer");
    }
    hl_free(&label);
    hl_init(&label, HM_ET_ARMOR_STAND);
    apply_label_data(&label, name, sizeof(name));
    hl_bake(&label);
    n = hl_vertices(&label, &es, pos, 0, 0, verts, 128);
    check(n != 0 && verts[0].y < 0.6f, "marker name at marker height");
    label.name_visible = 0;
    check(hl_vertices(&label, &es, pos, 0, 0, verts, 128) == 0, "hidden name");
    apply_label_data(&label, clear_name, sizeof(clear_name));
    check(label.mesh.n == 0 && label.text.len == 0, "cleared custom name removes old glyphs");
    hl_free(&label);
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
    test_armor_attribute();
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
            test_beds(m);
            test_tooltips(m);
            test_boss_title(m);
            test_named_hud_font(m);
            test_title_overlay(m);
            test_profile_and_bow(m);
            test_world_labels(m);
            test_nested_display_text();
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
