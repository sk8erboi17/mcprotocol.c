/* HIGH HUD text tests: the vanilla font metrics read from the real ascii.png,
 * the text-to-quads builder and the lines of the F3 screen, without a GPU.
 * Like high_mesh_test.c it includes render.m with RENDER_NO_METAL and reads the
 * Mojang assets at run time from $HIGH_ASSETS, ./assets or $MC_ASSETS; it is
 * skipped when they are missing. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high text (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high text: %s\n", what);
        failures++;
    }
}

static const char *find_assets(void)
{
    const char *candidates[3];
    int i;

    candidates[0] = getenv("HIGH_ASSETS");
    candidates[1] = "./assets";
    candidates[2] = getenv("MC_ASSETS");
    for (i = 0; i < 3; i++) {
        char probe[1100];
        FILE *f;

        if (candidates[i] == NULL || candidates[i][0] == '\0') continue;
        snprintf(probe, sizeof(probe), "%s/minecraft/textures/font/ascii.png", candidates[i]);
        f = fopen(probe, "rb");
        if (f != NULL) {
            fclose(f);
            return candidates[i];
        }
    }
    return NULL;
}

static int adv(char c)
{
    return hud_glyph_advance((unsigned char)c);
}

/* the glyph widths of the vanilla ascii.png, as the HUD font reads them from the atlas */
static void test_metrics(HMesher *m)
{
    Sprite *sp;

    hud_mesher = m;
    hud_font_init();
    check(hud_font_ready, "the font loads from the assets");
    if (!hud_font_ready) return;
    /* vanilla advances: visible width + 1 */
    check(adv(' ') == 4, "space advances 4 (space provider)");
    check(adv('A') == 6, "A advances 6");
    check(adv('a') == 6, "a advances 6");
    check(adv('i') == 2, "i advances 2");
    check(adv('!') == 2, "! advances 2");
    check(adv('.') == 2, ". advances 2");
    check(adv(':') == 2, ": advances 2");
    check(adv('l') == 3, "l advances 3");
    check(adv('I') == 4, "I advances 4");
    check(adv('t') == 4, "t advances 4");
    check(adv('f') == 5, "f advances 5");
    check(adv('k') == 5, "k advances 5");
    check(adv('0') == 6 && adv('9') == 6, "digits advance 6");
    check(hf_get(hf_cur(), ' ')->kind == HFG_EMPTY, "space has no glyph (space provider)");
    check(hf_get(hf_cur(), 'A')->kind == HFG_BITMAP, "A comes from a bitmap provider");
    check(hud_text_width("") == 0, "empty string has no width");
    check(hud_text_width("Hello") == adv('H') + adv('e') + adv('l') * 2 + adv('o'),
        "text width is the sum of the advances");
    /* a character of accented.png is a bitmap glyph, one the bitmap fonts do not have is not '?' */
    check(hf_get(hf_cur(), 0xE9)->kind == HFG_BITMAP, "e acute comes from accented.png");
    check(hud_glyph_advance(0xE9) == 6, "e acute advances 6 like e");
    check(hf_get(hf_cur(), 0x3B1)->kind == HFG_BITMAP, "alpha comes from nonlatin_european.png");
    check(hf_get(hf_cur(), '?')->kind == HFG_BITMAP, "? is a real glyph");
    check(hud_next_char(&(const char *){"\xE2\x96\x88"}) == 0x2588, "UTF-8 is decoded to a code point");
    sp = NULL;
    {
        /* the glyph pixels agree with the computed width: the last column of A is lit, none after it */
        HudBatch tb;
        const HFGlyph *g = hf_get(hf_cur(), 'A');
        int x, y, lit_last = 0, lit_after = 0, ox, oy;

        memset(&tb, 0, sizeof(tb));
        hud_batch = &tb;
        hf_emit(hf_cur(), g, 0.0f, 0.0f, 0xFFFFFFFFU, 0, 0);
        hud_batch = NULL;
        free(tb.v);
        check(g->tile >= 0, "A is baked into the pool");
        ox = (hf_pool.cx + g->tile % hf_pool.cw) * 16;
        oy = (hf_pool.cy + g->tile / hf_pool.cw) * 16;
        for (y = 0; y < 8; y++) {
            for (x = 0; x < 8; x++) {
                const uint8_t *p = m->atlas + ((size_t)(oy + y) * ATLAS_SIZE + (size_t)(ox + x)) * 4U;

                if (p[3] != 0U && x == (int)g->advance - 2) lit_last = 1;
                if (p[3] != 0U && x >= (int)g->advance - 1) lit_after = 1;
            }
        }
        check(lit_last && !lit_after, "no visible pixel past the computed width of A");
    }
    (void)sp;
}

static void test_builder(HMesher *m)
{
    HudBatch b;
    size_t i, k;
    int width;
    float u, v;

    memset(&b, 0, sizeof(b));
    hud_mesher = m;
    hud_batch = &b;
    /* plain text: one quad per visible glyph, spaces make none */
    hud_draw_text(10, 20, "Hi A", 0xFFFFFFFFU, 0);
    check(b.n == 3U * 4U, "'Hi A' builds 3 quads (the space has none)");
    width = hud_text_width("Hi A");
    check(width == adv('H') + adv('i') + adv(' ') + adv('A'), "text width of 'Hi A'");
    for (i = 0; i < b.n; i++) {
        check(b.v[i].u >= 0.0f && b.v[i].u <= 1.0f && b.v[i].v >= 0.0f && b.v[i].v <= 1.0f,
            "UVs are in 0..1");
    }
    for (k = 0; k < b.n / 4U; k++) {
        const HudVert *q = b.v + k * 4U;   /* TL, BL, BR, TR */

        check(q[0].y == 20.0f && q[1].y == 28.0f, "glyph quads are 8 pixels high at the line top");
        check(q[2].x - q[0].x == 8.0f, "a bitmap glyph quad is its whole 8 pixel cell (BakedSheetGlyph)");
        check(q[0].x == q[1].x && q[2].x == q[3].x, "quads are axis aligned");
        check(q[0].r == 255 && q[0].a == 255, "plain colour");
    }
    check(b.v[0].x == 10.0f, "the first glyph starts at x");
    check(b.v[4].x == 10.0f + (float)adv('H'), "the second glyph is one advance later");
    check(b.v[8].x == 10.0f + (float)(adv('H') + adv('i') + adv(' ')),
        "the glyph after a space skips its advance");

    /* the shadow: the same quads one pixel right and down, a quarter bright, drawn first */
    b.n = 0;
    hud_draw_text(10, 20, "Hi", 0xFFE0E0E0U, 1);
    check(b.n == 2U * 2U * 4U, "'Hi' with a shadow builds 4 quads");
    for (k = 0; k < 2U; k++) {
        const HudVert *sh = b.v + k * 4U, *fg = b.v + (k + 2U) * 4U;
        int c;

        for (c = 0; c < 4; c++) {
            check(sh[c].x == fg[c].x + 1.0f && sh[c].y == fg[c].y + 1.0f, "shadow offset is (1,1)");
            check(sh[c].u == fg[c].u && sh[c].v == fg[c].v, "shadow uses the same texels");
        }
        check(sh[0].r == 0x38 && sh[0].g == 0x38 && sh[0].b == 0x38 && sh[0].a == 255,
            "shadow colour is the foreground colour / 4");
        check(fg[0].r == 0xE0 && fg[0].g == 0xE0, "foreground colour");
    }

    /* a code point no provider has draws the missing glyph box, advance 6 */
    b.n = 0;
    hud_draw_text(0, 0, "\xF4\x8F\xBF\xBF", 0xFFFFFFFFU, 0);
    check(b.n == 4U, "a missing code point builds one quad");
    check(hud_text_width("\xF4\x8F\xBF\xBF") == 6, "the missing glyph advances 6");

    /* a rectangle samples the solid pixel of the atlas */
    b.n = 0;
    hud_fill(1.0f, 2.0f, 5.0f, 6.0f, 0x90505050U);
    hm_white_uv(m, &u, &v);
    check(b.n == 4U, "a rectangle is one quad");
    check(b.v[0].x == 1.0f && b.v[2].x == 5.0f && b.v[0].y == 2.0f && b.v[2].y == 6.0f,
        "rectangle corners");
    check(b.v[0].a == 0x90 && b.v[0].r == 0x50, "rectangle colour and alpha");
    check(b.v[0].u == u && b.v[0].v == v && b.v[2].u == u && b.v[2].v == v,
        "rectangle UV is the white pixel");
    hud_batch = NULL;
    free(b.v);
}

static void test_scale(void)
{
    check(hud_gui_scale(320, 240) == 1, "320x240 is scale 1");
    check(hud_gui_scale(100, 100) == 1, "tiny windows are scale 1");
    check(hud_gui_scale(1280, 720) == 3, "1280x720 is scale 3");
    check(hud_gui_scale(1920, 1080) == 4, "1920x1080 is scale 4");
    check(hud_gui_scale(2560, 1440) == 6, "2560x1440 is scale 6");
    check(hud_gui_scale(3000, 480) == 2, "the smaller axis decides");
}

static bool has_line(const HF3Lines *l, const char *text)
{
    int i;

    for (i = 0; i < l->n; i++) {
        if (strcmp(l->text[i], text) == 0) return true;
    }
    return false;
}

static void test_f3_lines(HMesher *m, HBlocks *blocks)
{
    HF3Info in;
    HF3Lines left, right;
    HudBatch b;
    int state = hb_find(blocks, "oak_stairs", "facing=east,half=top,shape=straight,waterlogged=false");
    int i;

    memset(&in, 0, sizeof(in));
    in.fps = 120;
    in.sectionsDrawn = 37; in.sectionsMeshed = 374;
    in.entitiesDrawn = 3; in.entitiesTotal = 25;
    in.x = -12.5; in.y = 64.0; in.z = 100.25;
    in.yaw = 0.0f; in.pitch = 12.34f;
    in.haveLight = true; in.sky = 15; in.block = 3;
    in.blocks = blocks;
    hf3_left(&left, &in);
    check(strcmp(left.text[0], "Minecraft 26.3 (mcprotocol render prototype)") == 0, "title line");
    check(has_line(&left, "120 fps"), "fps line");
    check(has_line(&left, "C: 37/374 sections"), "sections line");
    check(has_line(&left, "E: 3/25"), "entities line");
    check(has_line(&left, "XYZ: -12.500 / 64.00000 / 100.250"), "XYZ uses %.3f / %.5f / %.3f");
    check(has_line(&left, "Block: -13 64 100"), "block position floors");
    check(has_line(&left, "Chunk: 3 0 4 in -1 4 6"), "chunk relative and section coordinates");
    check(has_line(&left, "Facing: south (Towards positive Z) (0.0 / 12.3)"), "facing south at yaw 0");
    check(has_line(&left, "Client Light: 15 (15 sky, 3 block)"), "light line");
    check(!has_line(&left, "Targeted Block: 0, 0, 0"), "no target without a hit");
    for (i = 0; i < left.n; i++) check(strncmp(left.text[i], "Targeted", 8) != 0, "no targeted lines");

    in.yaw = 90.0f; hf3_left(&left, &in);
    check(has_line(&left, "Facing: west (Towards negative X) (90.0 / 12.3)"), "yaw 90 faces west");
    in.yaw = 180.0f; hf3_left(&left, &in);
    check(has_line(&left, "Facing: north (Towards negative Z) (-180.0 / 12.3)"), "yaw 180 faces north");
    in.yaw = -90.0f; hf3_left(&left, &in);
    check(has_line(&left, "Facing: east (Towards positive X) (-90.0 / 12.3)"), "yaw -90 faces east");
    in.yaw = 725.0f; hf3_left(&left, &in);
    check(has_line(&left, "Facing: south (Towards positive Z) (5.0 / 12.3)"), "yaw wraps");

    check(state >= 0, "oak_stairs state exists");
    in.haveBlock = true; in.blockX = 5; in.blockY = 63; in.blockZ = -7; in.blockState = state;
    in.haveEntity = true; in.entityId = 42; in.entityType = 7;
    hf3_left(&left, &in);
    check(has_line(&left, "Targeted Block: 5, 63, -7"), "targeted block line");
    check(has_line(&left, "minecraft:oak_stairs"), "targeted block id");
    check(has_line(&left, "facing: east") && has_line(&left, "half: top") &&
        has_line(&left, "shape: straight") && has_line(&left, "waterlogged: false"),
        "targeted block properties");
    check(has_line(&left, "Targeted Entity: type 7, id 42"), "targeted entity line");

    memset(&in, 0, sizeof(in));
    in.gpu = "Apple M1 Pro"; in.cpu = "Apple M1 Pro";
    in.displayW = 2560; in.displayH = 1440; in.guiScale = 6;
    in.haveFrameTimes = true; in.cpuMs = 1.234; in.gpuMs = 5.678;
    in.residentMB = 512.4; in.physicalMB = 16384.0;
    in.sectionsDrawn = 10; in.sectionsMeshed = 20; in.vertices = 1048576U / 16U; in.draws = 33; in.queued = 2;
    hf3_right(&right, &in);
    check(has_line(&right, "Metal: Apple M1 Pro") && has_line(&right, "CPU: Apple M1 Pro"), "GPU and CPU lines");
    check(has_line(&right, "Display: 2560x1440 (GUI scale 6)"), "display line");
    check(has_line(&right, "Frame: CPU 1.23 ms / GPU 5.68 ms"), "frame time line");
    check(has_line(&right, "Memory: 512 MB resident of 16384 MB"), "memory line");
    check(has_line(&right, "Vertices: 65536 (1.0 MB)"), "vertex line");
    in.haveFrameTimes = false; in.residentMB = 0.0; in.gpu = NULL;
    hf3_right(&right, &in);
    check(!has_line(&right, "Frame: CPU 0.00 ms / GPU 0.00 ms") && right.text[0][0] == 'C',
        "unknown data is not invented");

    /* the layout: strips first, right column flush to the right edge */
    memset(&b, 0, sizeof(b));
    hf3_left(&left, &in);
    hf3_right(&right, &in);
    hud_mesher = m;
    hud_batch = &b;
    hf3_draw(&left, &right, 427, 1);
    hud_batch = NULL;
    check(b.n > 0U && b.n % 4U == 0U, "the F3 screen builds whole quads");
    check(b.v[0].x == 1.0f && b.v[0].y == 1.0f && b.v[0].a == 0x90, "the first strip starts at (1,1)");
    check(b.v[2].y == 10.0f, "a strip is 9 pixels tall");
    {
        float maxx = 0.0f;
        size_t k;

        for (k = 0; k < b.n; k++) {
            /* a glyph quad is its whole cell: its blank right part may pass the edge (vanilla too) */
            check(b.v[k].x >= 0.0f && b.v[k].x <= 427.0f + (b.v[k].a == 0x90 ? 0.0f : 8.0f), "everything stays inside the HUD");
            if (b.v[k].a == 0x90 && b.v[k].x > maxx) maxx = b.v[k].x;
        }
        check(maxx == 427.0f - 1.0f, "the right strip ends one pixel from the edge (2 - 1)");
    }
    free(b.v);
}

int main(void)
{
    const char *assets = find_assets();
    char path[1200];
    HMesher *mesher;
    HBlocks *blocks;

    if (assets == NULL) {
        puts("SKIP high text (no assets: set HIGH_ASSETS or MC_ASSETS)");
        return 0;
    }
    snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
    blocks = hb_load(path);
    check(blocks != NULL, "blocks.json loads");
    if (blocks == NULL) return 1;
    mesher = hm_create(assets, blocks);
    check(mesher != NULL, "the mesher loads (atlas with the font page)");
    if (mesher == NULL) return 1;
    test_metrics(mesher);
    test_builder(mesher);
    test_scale();
    test_f3_lines(mesher, blocks);
    hm_destroy(mesher);
    hb_free(blocks);
    if (failures != 0) {
        fprintf(stderr, "high text: %d failure(s)\n", failures);
        return 1;
    }
    puts("high text: ok");
    return 0;
}

#endif
