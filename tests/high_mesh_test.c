/* HIGH mesher tests: block states -> models -> quads, culling, atlas UVs and
 * light, without a GPU. The test includes render.m with RENDER_NO_METAL (its
 * pure C part: JSON, PNG, block table, mesher) and links api.c for the world.
 *
 * It reads the Mojang assets at run time from $HIGH_ASSETS, ./assets or
 * $MC_ASSETS (git-ignored; reports/blocks.json comes from `make high-data`)
 * and is skipped when they are missing. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high mesh (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high mesh: %s\n", what);
        failures++;
    }
}

static HBlocks *blocks;
static HMesher *mesher;
static McWorld *world;

static int S(const char *name, const char *props)
{
    int id = hb_find(blocks, name, props);

    if (id < 0) fprintf(stderr, "unknown state %s [%s]\n", name, props != NULL ? props : "");
    return id;
}

static void put(int x, int y, int z, int state)
{
    McError err;

    mc_error_clear(&err);
    if (!mc_world_set_block(world, x, y, z, state, &err)) {
        fprintf(stderr, "set_block failed at %d %d %d\n", x, y, z);
        failures++;
    }
}

/* Clears a 8x8x8 cube of the test area around (cx, 64, cz). */
static void clear_area(int cx, int cz)
{
    int x, y, z;

    for (y = 60; y < 70; y++) {
        for (z = cz - 4; z < cz + 4; z++) {
            for (x = cx - 4; x < cx + 4; x++) put(x, y, z, 0);
        }
    }
}

typedef struct {
    double x, y, z;
    float u, v;
    uint8_t r, g, b, sky, blk;
    int layer;
} TV;

static TV tv[100000];
static size_t ntv;
static size_t layer_vertices[HM_LAYERS];

/* Meshes the sections around the area and flattens the vertices to tv[]. */
static size_t mesh_area(int cx, int cz, HMesh *unused)
{
    McError err;
    HMesh part;
    int sx, sy, sz, layer;

    (void)unused;
    mc_world_light_update(world, &err);
    memset(&part, 0, sizeof(part));
    ntv = 0;
    memset(layer_vertices, 0, sizeof(layer_vertices));
    for (sx = (cx - 4) >> 4; sx <= (cx + 3) >> 4; sx++) {
        for (sz = (cz - 4) >> 4; sz <= (cz + 3) >> 4; sz++) for (sy = 3; sy <= 4; sy++) {
            if (!hm_mesh_section(mesher, world, sx, sy, sz, &part)) continue;
            for (layer = 0; layer < HM_LAYERS; layer++) {
                const HVertexBuf *b = &part.layer[layer];
                size_t i;

                for (i = 0; i < b->count && ntv < sizeof(tv) / sizeof(tv[0]); i++) {
                    const HVertex *v = &b->v[i];
                    TV *t = &tv[ntv++];

                    t->x = hv_x(b, v); t->y = hv_y(b, v); t->z = hv_z(b, v);
                    t->u = (float)v->u / 65535.0f; t->v = (float)v->v / 65535.0f;
                    t->r = v->r; t->g = v->g; t->b = v->b; t->sky = v->sky; t->blk = v->blk;
                    t->layer = layer;
                    layer_vertices[layer]++;
                }
            }
        }
    }
    hm_mesh_free(&part);
    return ntv / 4U;
}

static const char *find_assets(void)
{
    static char path[1024];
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
            snprintf(path, sizeof(path), "%s", candidates[i]);
            return path;
        }
    }
    return NULL;
}

static void test_blocks(void)
{
    int stone = S("stone", NULL);
    int stairs = S("oak_stairs", "facing=east,half=top,shape=inner_left");

    check(stone > 0, "stone has a state id");
    check(strcmp(hb_name(blocks, stone), "minecraft:stone") == 0, "stone name");
    check(stairs > 0 && strcmp(hb_prop(blocks, stairs, "half"), "top") == 0, "stairs half");
    check(strcmp(hb_prop(blocks, stairs, "shape"), "inner_left") == 0, "stairs shape");
    check(hb_find(blocks, "air", NULL) == 0, "air is state 0");
    check(hb_find(blocks, "no_such_block", NULL) < 0, "unknown block");
    check(hb_state_count(blocks) > 35000, "state count");
}

static void test_cube_and_culling(void)
{
    HMesh mesh;
    int stone = S("stone", NULL);
    size_t quads;

    memset(&mesh, 0, sizeof(mesh));
    (void)mesh;
    clear_area(0, 0);
    put(0, 64, 0, stone);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 6U, "a lone stone cube has 6 quads");
    check(layer_vertices[HM_SOLID] == 24U, "stone is in the solid layer");
    check(hm_state_occlusion(mesher, stone) == 63, "stone occludes all faces");
    put(1, 64, 0, stone);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 10U, "two touching cubes hide the shared faces (10 quads)");
    put(0, 65, 0, stone);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 14U, "an L of three cubes has 14 quads");
}

static void test_shapes(void)
{
    HMesh mesh;
    int stair = S("oak_stairs", "facing=east,half=bottom,shape=straight");
    int slab = S("oak_slab", "type=bottom,waterlogged=false");
    int dslab = S("oak_slab", "type=double,waterlogged=false");
    int torch = S("torch", NULL);
    int stone = S("stone", NULL);
    size_t quads;

    memset(&mesh, 0, sizeof(mesh));
    (void)mesh;
    check(hm_state_quads(mesher, stair) == 11, "a straight stair has 11 model quads");
    check(hm_state_quads(mesher, slab) == 6, "a slab has 6 model quads");
    check(hm_state_quads(mesher, torch) == 6, "a torch has 6 model quads");
    check(hm_state_occlusion(mesher, slab) == (1 << D_DOWN), "a bottom slab occludes only its bottom");
    check(hm_state_occlusion(mesher, dslab) == 63, "a double slab occludes everything");
    check(hm_state_occlusion(mesher, torch) == 0, "a torch occludes nothing");
    check(hm_state_occlusion(mesher, stair) != 0 && hm_state_occlusion(mesher, stair) != 63,
        "a stair occludes some faces");

    clear_area(0, 0);
    put(0, 64, 0, stair);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 11U, "a lone stair meshes 11 quads");
    clear_area(0, 0);
    put(0, 64, 0, torch);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 6U, "a torch meshes 6 quads (nothing to cull)");
    clear_area(0, 0);
    put(0, 64, 0, slab);
    put(0, 63, 0, stone);
    quads = mesh_area(0, 0, &mesh);
    /* slab on stone: slab down face hidden by stone top (full face) and the
     * stone's top face is hidden by the slab's occluding bottom */
    if (quads != 10U) fprintf(stderr, "slab on stone quads=%zu\n", quads);
    check(quads == 5U + 5U, "slab on stone hides the touching faces");
}

static void test_uv_and_atlas(void)
{
    HMesh mesh;
    int stone = S("stone", NULL);
    float u0, v0, u1, v1;
    int layer = -1;
    size_t i;
    int ok = 1;
    int w, h;
    const uint8_t *atlas;

    memset(&mesh, 0, sizeof(mesh));
    (void)mesh;
    clear_area(0, 0);
    put(0, 64, 0, stone);
    mesh_area(0, 0, &mesh);
    check(hm_sprite(mesher, "block/stone", &u0, &v0, &u1, &v1, &layer), "stone sprite");
    check(layer == HM_SOLID, "stone texture is opaque");
    for (i = 0; i < ntv; i++) {
        const TV *v = &tv[i];

        if (v->u < u0 - 1e-4f || v->u > u1 + 1e-4f || v->v < v0 - 1e-4f || v->v > v1 + 1e-4f) ok = 0;
        if (v->u < 0.0f || v->u > 1.0f || v->v < 0.0f || v->v > 1.0f) ok = 0;
    }
    check(ok, "stone UVs stay inside the stone sprite and the atlas");
    atlas = hm_atlas(mesher, &w, &h, NULL);
    check(w == ATLAS_SIZE && h == ATLAS_SIZE, "atlas size");
    {
        /* the stone sprite is grey, opaque and not the white placeholder */
        int px = (int)(u0 * (float)w) + 3, py = (int)(v0 * (float)h) + 3;
        const uint8_t *p = atlas + ((size_t)py * (size_t)w + (size_t)px) * 4U;

        check(p[3] == 255 && !(p[0] == 255 && p[1] == 255 && p[2] == 255), "stone pixel");
        check(abs(p[0] - p[1]) < 20 && abs(p[1] - p[2]) < 20, "stone is grey");
    }
    check(hm_sprite(mesher, "block/oak_leaves", &u0, &v0, &u1, &v1, &layer) && layer == HM_CUTOUT,
        "leaves have cut-out texels");
    check(hm_sprite(mesher, "block/glass", &u0, &v0, &u1, &v1, &layer) && layer != HM_SOLID,
        "glass is not solid");
    check(hm_sprite(mesher, "block/water_still", &u0, &v0, &u1, &v1, &layer) && layer == HM_TRANSLUCENT,
        "water texture is translucent");
    check(hm_sprite(mesher, "block/no_such_texture_xyz", &u0, &v0, &u1, &v1, &layer),
        "a missing texture gets the placeholder");
}

static void test_smooth_light(void)
{
    /* LightCoordsUtil.smoothBlend in 26.3, divided by 16 into light levels. */
    static Cache c;
    int center = CI(2, 3, 2);
    const float p[3] = {1, 1, 1};
    float sky, block, ao;
    c.sky[center] = 12;
    c.blk[center] = 4;
    c.blk[CI(3, 3, 2)] = 8;
    c.sky[CI(3, 3, 3)] = 6;
    corner_light(mesher, &c, 2, 2, 2, D_UP, p, &sky, &block, &ao);
    check(sky == 10.5f && block == 4.0f && ao == 1, "torch in tree shade inherits only sky");
    memset(&c, 0, sizeof(c));
    c.sky[center] = 2;
    c.blk[center] = 1;
    corner_light(mesher, &c, 2, 2, 2, D_UP, p, &sky, &block, &ao);
    check(sky == 0.5f && block == 0.25f, "dark neighbors stay dark at level two");
    c.blk[center] = 3;
    corner_light(mesher, &c, 2, 2, 2, D_UP, p, &sky, &block, &ao);
    check(sky == 2 && block == 3, "block light above two fills dark samples");

    MElem element = {.to = {16, 16, 16}, .shade_dir = D_UP};
    element.face[D_EAST].cull = -1;
    Sprite sprite = {0};
    Quad q = {0};
    bake_sprite_face(&element, D_EAST, 0, 0, 0, &sprite, 0, &q);
    check(q.dir == D_UP && q.cull == -1 && q.light_face == D_EAST + 1,
        "an uncullable outer face samples across its normal despite a shade override");
    element.to[0] = 8;
    bake_sprite_face(&element, D_EAST, 0, 0, 0, &sprite, 0, &q);
    check(!q.light_face, "an inset face samples its own block");
    Model *grass = model_get(mesher, "block/short_grass", 0);
    check(grass && grass->flat_light, "short grass inherits flat lighting from tinted_cross");
}

static void test_light(void)
{
    HMesh mesh;
    int stone = S("stone", NULL);
    int torch = S("torch", NULL);
    size_t i;
    int top_sky = 0, east_blk = 0;

    memset(&mesh, 0, sizeof(mesh));
    (void)mesh;
    clear_area(0, 0);
    put(0, 64, 0, stone);
    mesh_area(0, 0, &mesh);
    /* top face: vertices at y = 65 */
    for (i = 0; i < ntv; i++) {
        const TV *v = &tv[i];

        if (v->y > 64.99) top_sky = v->sky > top_sky ? v->sky : top_sky;
    }
    check(top_sky == 255, "the top of a cube in the open has sky light 15");
    put(1, 64, 0, torch);
    mesh_area(0, 0, &mesh);
    for (i = 0; i < ntv; i++) {
        const TV *v = &tv[i];

        if (v->x > 0.99 && v->x < 1.01 && v->y > 63.99 && v->y < 65.01) {
            east_blk = v->blk > east_blk ? v->blk : east_blk;
        }
    }
    check(east_blk > 0, "the face next to a torch has block light");
    check(east_blk < 255, "block light stays below the maximum");
}

static void test_tint_and_fluid(void)
{
    HMesh mesh;
    int grass = S("grass_block", "snowy=false");
    int water = S("water", "level=0");
    size_t quads;
    size_t i;
    uint32_t gc = hm_grass_color(mesher);
    int tinted = 0;

    memset(&mesh, 0, sizeof(mesh));
    (void)mesh;
    clear_area(0, 0);
    put(0, 64, 0, grass);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 6U + 4U, "a grass block has 6 faces + 4 overlay faces");
    for (i = 0; i < ntv; i++) {
        const TV *v = &tv[i];

        if (v->y > 64.99 && v->r == (uint8_t)((gc >> 16) & 255U)) tinted = 1;
    }
    check(tinted, "the top of grass is tinted with the plains grass colour");
    check(gc != 0U && ((gc >> 8) & 255U) > ((gc >> 16) & 255U), "grass colour is green");

    clear_area(0, 0);
    put(0, 64, 0, water);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 6U && layer_vertices[HM_TRANSLUCENT] == 24U, "a lone water block has 6 translucent quads");
    {
        double top = 0.0;

        for (i = 0; i < ntv; i++) {
            if (tv[i].y > top) top = tv[i].y;
        }
        /* FluidRenderer corner average of a lone source: (8/9 * 10) / (10 + 1 + 1) = 0.7407, less 0.001 */
        check(top < 64.75 && top > 64.73, "a lone water source corner height follows FluidRenderer");
    }
    put(1, 64, 0, water);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 10U, "touching water blocks share no face");
}

static void test_glass(void)
{
    HMesh mesh;
    int glass = S("glass", NULL);
    size_t quads;

    memset(&mesh, 0, sizeof(mesh));
    (void)mesh;
    clear_area(0, 0);
    put(0, 64, 0, glass);
    put(1, 64, 0, glass);
    quads = mesh_area(0, 0, &mesh);
    check(quads == 10U, "two glass blocks hide the face between them");
    check(hm_state_occlusion(mesher, glass) == 0, "glass does not occlude");
}

/* Meshes a hand-made snapshot of section (0, 4, 0): every cell air with full
 * sky light, a stone at local (15, 8, 8), and the column of cells past +x
 * set to "state" (-1 = chunk not loaded). Returns the quads in the solid
 * layer; *top_min_r is the lowest red of the vertices of the top face. */
static size_t mesh_edge_block(int east_state, int *top_min_r)
{
    static Cache c;
    HMesh mesh;
    int x, y, z, stone = S("stone", NULL);
    size_t i, quads;

    for (y = 0; y < CN; y++) for (z = 0; z < CN; z++) for (x = 0; x < CN; x++) {
        c.st[CI(x, y, z)] = 0;
        c.sky[CI(x, y, z)] = 15;
        c.blk[CI(x, y, z)] = 0;
        if (x == 17) c.st[CI(x, y, z)] = (int16_t)east_state;
    }
    c.st[CI(16, 9, 9)] = (int16_t)stone;
    memset(&mesh, 0, sizeof(mesh));
    hm_mesh_cache(mesher, &c, 0, 4, 0, &mesh);
    quads = mesh.layer[HM_SOLID].count / 4U;
    *top_min_r = 255;
    for (i = 0; i + 3 < mesh.layer[HM_SOLID].count; i += 4) {
        const HVertexBuf *lb = &mesh.layer[HM_SOLID];
        int k, top = 1;

        for (k = 0; k < 4; k++) if (hv_y(lb, &lb->v[i + (size_t)k]) < 4 * 16 + 8.99) top = 0;
        for (k = 0; k < 4 && top; k++) if (lb->v[i + (size_t)k].r < *top_min_r) *top_min_r = lb->v[i + (size_t)k].r;
    }
    hm_mesh_free(&mesh);
    return quads;
}

static void test_light_floor(void)
{
    float g;
    int ok = 1;

    for (g = 0.0f; g <= 1.001f; g += 0.5f) {
        float prev = -1.0f, l;

        check(hm_light_brightness(0.0f, g) >= 0.02f, "light 0 keeps an ambient floor");
        check(hm_light_brightness(0.0f, g) <= 0.1f, "the floor is dim");
        check(hm_light_brightness(1.0f, g) >= 0.99f, "full light is full brightness");
        check(hm_light_brightness(1.0f, g) <= 1.0f, "brightness never exceeds 1");
        for (l = 0.0f; l <= 1.001f; l += 1.0f / 15.0f) {
            float b = hm_light_brightness(l, g);

            if (b < prev) ok = 0;
            prev = b;
        }
    }
    check(ok, "brightness grows with the light level");
    check(hm_light_brightness(-1.0f, 0.5f) == hm_light_brightness(0.0f, 0.5f), "light below 0 clamps");
    check(hm_light_brightness(2.0f, 0.5f) == hm_light_brightness(1.0f, 0.5f), "light above 1 clamps");
}

static void test_unloaded_neighbour(void)
{
    int top_r = 0;

    check(mesh_edge_block(-1, &top_r) == 6U, "a face towards an unloaded neighbour shows");
    check(top_r == 255, "an unloaded neighbour does not darken the corner (no occlusion)");
    check(mesh_edge_block(0, &top_r) == 6U, "a face towards an air neighbour shows");
    check(mesh_edge_block(S("stone", NULL), &top_r) == 5U, "a face towards a loaded stone is culled");
}

static void test_empty_section(void)
{
    McError err;
    HMesh part;
    Cache *c;
    int empty = 0;
    int stone = S("stone", NULL);

    memset(&part, 0, sizeof(part));
    clear_area(0, 0);
    mc_world_light_update(world, &err);
    c = hm_snapshot(world, 0, 4, 0, &empty);
    check(c == NULL && empty == 1, "a section of air only is empty and skipped");
    put(0, 64, 0, stone);
    mc_world_light_update(world, &err);
    c = hm_snapshot(world, 0, 4, 0, &empty);
    check(c != NULL && empty == 0, "a section with one block is not skipped");
    free(c);
    /* a block in the border of the next section does not make this one solid ... */
    c = hm_snapshot(world, 0, 3, 0, &empty);
    check(c == NULL && empty == 1, "the section below a lone block is empty");
    /* ... but a block on its top layer does */
    put(0, 63, 0, stone);
    mc_world_light_update(world, &err);
    c = hm_snapshot(world, 0, 3, 0, &empty);
    check(c != NULL && empty == 0, "a block on the last layer of a section counts");
    free(c);
    check(hm_mesh_section(mesher, world, 0, 3, 0, &part) == 1 && part.layer[HM_SOLID].count == 20U,
        "the section meshes its own faces (5 of the stone at y=63)");
    hm_mesh_free(&part);
    clear_area(0, 0);
    mc_world_light_update(world, &err);
}

static void test_light_hash(void)
{
    McError err;
    int empty = 0;
    Cache *c;
    uint32_t before, after;

    clear_area(0, 0);
    put(0, 64, 0, S("stone", NULL));
    mc_world_light_update(world, &err);
    c = hm_snapshot(world, 0, 4, 0, &empty);
    check(c != NULL, "snapshot for the light hash");
    if (c == NULL) return;
    before = hm_section_light_hash(world, 0, 4, 0);
    check(c->light_hash == before, "the snapshot hash is the one the watcher computes");
    free(c);
    put(2, 64, 0, S("torch", NULL));
    check(hm_section_light_hash(world, 0, 4, 0) == before,
        "the hash stays until the light engine ran (queued changes are not light yet)");
    mc_world_light_update(world, &err);
    after = hm_section_light_hash(world, 0, 4, 0);
    check(after != before, "the hash changes when the light engine changes the light");
    clear_area(0, 0);
    mc_world_light_update(world, &err);
}

static void test_entity_boxes(void)
{
    double bb[6] = {1.0, 2.0, 3.0, 1.5, 2.5, 3.5}, box[6];
    uint8_t r, g, b;

    check(!hm_entity_boxed(HM_ET_MARKER) && !hm_entity_boxed(HM_ET_INTERACTION) &&
        !hm_entity_boxed(HM_ET_ITEM_DISPLAY) && !hm_entity_boxed(HM_ET_TEXT_DISPLAY) &&
        !hm_entity_boxed(HM_ET_BLOCK_DISPLAY) && !hm_entity_boxed(HM_ET_AREA_EFFECT_CLOUD),
        "markers, interaction boxes, displays and clouds get no box");
    check(hm_entity_boxed(HM_ET_ITEM) && hm_entity_boxed(HM_ET_PLAYER) && hm_entity_boxed(101),
        "items, players and mobs get a box");
    hm_entity_box(HM_ET_ITEM, bb, box);
    check(box[0] == 1.0 && box[3] == 1.5, "an item keeps its own small box");
    hm_entity_box(HM_ET_EXPERIENCE_ORB, bb, box);
    check(fabs((box[3] - box[0]) - 0.25) < 1e-9 && fabs((box[0] + box[3]) * 0.5 - 1.25) < 1e-9,
        "an experience orb is a 0.25 cube around its centre");
    hm_entity_color(HM_ET_ITEM, &r, &g, &b);
    check(r > 200 && b < 120, "items are yellow");
    hm_entity_color(60, &r, &g, &b);
    check(r >= 70 && g >= 70 && b >= 60, "mob colours are not near black");
    {
        HVertexBuf buf;
        HMesher *m = mesher;

        memset(&buf, 0, sizeof(buf));
        hm_emit_box(m, &buf, 0, 0, 0, 1, 1, 1, 200, 200, 200, 255, 3, 7);
        check(buf.count == 24U && buf.v[0].sky == 3 * 17 && buf.v[0].blk == 7 * 17,
            "a box carries the light of its position");
        free(buf.v);
    }
}

/* Bounding box of the quads of a lone state at (0, 64, 0); returns the quad count. */
static size_t lone_box(int state, double lo[3], double hi[3])
{
    HMesh mesh;
    size_t quads, i;

    memset(&mesh, 0, sizeof(mesh));
    clear_area(0, 0);
    put(0, 64, 0, state);
    quads = mesh_area(0, 0, &mesh);
    lo[0] = lo[1] = lo[2] = 1e9;
    hi[0] = hi[1] = hi[2] = -1e9;
    for (i = 0; i < ntv; i++) {
        double p[3] = {tv[i].x, tv[i].y - 64.0, tv[i].z};
        int c;

        for (c = 0; c < 3; c++) {
            if (p[c] < lo[c]) lo[c] = p[c];
            if (p[c] > hi[c]) hi[c] = p[c];
        }
    }
    return quads;
}

static int near(double a, double b) { return fabs(a - b) < 0.002; }

/* Blocks vanilla draws with block entity renderers show their outline in the particle
 * texture, not nothing. */
static void test_standins(void)
{
    double lo[3], hi[3];
    size_t q;

    q = lone_box(S("chest", "type=single,facing=north,waterlogged=false"), lo, hi);
    check(q == 6U, "a chest stand-in is a box");
    check(near(lo[0], 1.0 / 16) && near(hi[0], 15.0 / 16) && near(lo[1], 0.0) &&
        near(hi[1], 14.0 / 16) && near(lo[2], 1.0 / 16) && near(hi[2], 15.0 / 16),
        "the chest stand-in has the chest outline");
    lone_box(S("chest", "type=left,facing=north,waterlogged=false"), lo, hi);
    check(near(lo[0], 1.0 / 16) && near(hi[0], 1.0), "the left half of a north chest reaches east");
    lone_box(S("chest", "type=right,facing=north,waterlogged=false"), lo, hi);
    check(near(lo[0], 0.0) && near(hi[0], 15.0 / 16), "the right half of a north chest reaches west");
    q = lone_box(S("red_shulker_box", "facing=up"), lo, hi);
    check(q == 6U && near(lo[0], 0.0) && near(hi[1], 1.0), "a shulker box is a full cube");
    q = lone_box(S("white_wall_banner", "facing=north"), lo, hi);
    check(q == 6U && near(lo[2], 14.0 / 16) && near(hi[2], 1.0) && near(hi[1], 12.0 / 16),
        "a north wall banner is against the south wall");
    q = lone_box(S("skeleton_skull", "powered=false,rotation=0"), lo, hi);
    check(q == 6U && near(hi[1], 8.0 / 16), "a skull is half a block high");
    q = lone_box(S("end_portal", NULL), lo, hi);
    check(q == 6U && near(hi[1], 12.0 / 16), "the end portal is a slab of 12/16");
    check(hm_state_quads(mesher, S("barrier", "waterlogged=false")) == 0, "barrier draws nothing");
}

/* x of the highest and of the lowest vertex of a lone state (to see which way it leans). */
static void lean_of(int state, double *top_x, double *top_z, double *bottom_x, double *bottom_z)
{
    double lo = 1e9, hi = -1e9, sx0 = 0, sz0 = 0, sx1 = 0, sz1 = 0;
    int n0 = 0, n1 = 0;
    size_t i;
    HMesh mesh;

    memset(&mesh, 0, sizeof(mesh));
    clear_area(0, 0);
    put(0, 64, 0, state);
    mesh_area(0, 0, &mesh);
    for (i = 0; i < ntv; i++) {
        if (tv[i].y < lo) lo = tv[i].y;
        if (tv[i].y > hi) hi = tv[i].y;
    }
    for (i = 0; i < ntv; i++) {
        if (tv[i].y < lo + 0.01) { sx0 += tv[i].x; sz0 += tv[i].z; n0++; }
        if (tv[i].y > hi - 0.01) { sx1 += tv[i].x; sz1 += tv[i].z; n1++; }
    }
    *bottom_x = sx0 / (n0 > 0 ? n0 : 1);
    *bottom_z = sz0 / (n0 > 0 ? n0 : 1);
    *top_x = sx1 / (n1 > 0 ? n1 : 1);
    *top_z = sz1 / (n1 > 0 ? n1 : 1);
}

/* A wall torch leans away from its wall: the top is further out than the foot. */
static void test_wall_torch_lean(void)
{
    static const struct { const char *facing; int dx, dz; } dirs[4] = {
        {"east", 1, 0}, {"west", -1, 0}, {"north", 0, -1}, {"south", 0, 1}
    };
    int k;

    for (k = 0; k < 4; k++) {
        char props[32];
        double tx, tz, bx, bz, out;

        snprintf(props, sizeof(props), "facing=%s", dirs[k].facing);
        lean_of(S("wall_torch", props), &tx, &tz, &bx, &bz);
        out = (tx - bx) * dirs[k].dx + (tz - bz) * dirs[k].dz;
        check(out > 0.05, "a wall torch leans away from its wall");
    }
}

/* The audit of a loaded world lists the distinct states it holds, with their counts. */
static void test_world_states(void)
{
    int *list = NULL, n, i, deepslate = S("deepslate", "axis=y"), found = 0;
    long *counts = NULL;

    check(deepslate > 32767, "deepslate has a state id past 16 bits (the audit's reason to be)");
    clear_area(0, 0);
    put(0, 64, 0, deepslate);
    put(1, 64, 0, deepslate);
    put(2, 64, 0, S("stone", NULL));
    n = hm_world_states(world, 0, 0, 0, hb_state_count(blocks), &list, &counts);
    check(n >= 2, "the world scan finds the states");
    for (i = 0; i < n; i++) {
        if (list[i] == deepslate) { found = 1; check(counts[i] >= 2, "two deepslate cells counted"); }
    }
    check(found, "the world scan finds a state past 32767");
    free(list);
    free(counts);
    clear_area(0, 0);
}

/* The variant choice uses java.util.Random seeded with Mth.getSeed. */
static void test_variant_random(void)
{
    JRand r;
    int i, hits[4] = {0, 0, 0, 0};

    jr_seed(&r, 42);
    check(jr_next(&r, 32) == -1170105035, "java.util.Random(42).nextInt() == -1170105035");
    jr_seed(&r, 42);
    check(jr_next_int(&r, 10) == 0, "java.util.Random(42).nextInt(10) == 0");
    check(mth_get_seed(0, 0, 0) == 0, "Mth.getSeed(0,0,0) == 0");
    check(mth_get_seed(1, 0, 0) != mth_get_seed(0, 0, 1), "Mth.getSeed differs per axis");
    for (i = 0; i < 400; i++) {
        jr_seed(&r, mth_get_seed(i, 70, i * 3));
        hits[jr_next_int(&r, 4)]++;
    }
    for (i = 0; i < 4; i++) check(hits[i] > 60, "weighted variants are spread");
}

/* Every block state of the 26.3 table, one alone in a cell of air, meshed. */
static void test_audit_all(void)
{
    int n = hb_state_count(blocks), problems;
    HAuditRow *rows = hm_audit(mesher, NULL, n);
    const char *path = getenv("HIGH_AUDIT_REPORT");
    FILE *f = path != NULL && path[0] != '\0' ? fopen(path, "w") : stdout;

    check(rows != NULL, "audit rows");
    if (rows == NULL) return;
    problems = hm_audit_report(mesher, rows, n, f != NULL ? f : stdout, f != NULL && f != stdout);
    if (f != NULL && f != stdout) fclose(f);
    check(problems == 0, "no block state with a problem");
    /* the deliberate lists are closed: anything else without quads is a defect */
    {
        int i, standin = 0, hidden = 0, with_quads = 0;

        for (i = 0; i < n; i++) {
            const char *nm = strip_ns(hb_name(blocks, rows[i].state));

            if (rows[i].flags & HA_STANDIN) {
                standin++;
                check(rows[i].quads > 0, "a stand-in has quads");
                check(strstr(nm, "chest") != NULL || strstr(nm, "banner") != NULL ||
                    strstr(nm, "shulker_box") != NULL || strstr(nm, "_head") != NULL ||
                    strstr(nm, "_skull") != NULL || strstr(nm, "golem_statue") != NULL ||
                    strcmp(nm, "decorated_pot") == 0 || strcmp(nm, "conduit") == 0 ||
                    strcmp(nm, "end_portal") == 0 || strcmp(nm, "end_gateway") == 0,
                    "unexpected stand-in block");
            }
            if (rows[i].flags & HA_EMPTYMODEL) {
                check(strcmp(nm, "bubble_column") == 0 || strcmp(nm, "pitcher_crop") == 0,
                    "unexpected empty model");
            }
            if (rows[i].flags & HA_EMPTYMP) {
                check(strstr(nm, "_wall") != NULL, "unexpected empty multipart");
            }
            if (rows[i].flags & HA_HIDDEN) {
                hidden++;
                check(rows[i].quads == 0, "hidden blocks emit nothing");
            }
            if (rows[i].quads > 0) with_quads++;
        }
        check(standin > 700, "stand-ins exist");
        check(hidden == 50, "hidden technical blocks");
        check(with_quads > n - 4000, "nearly every state has quads");
    }
    free(rows);
}

int main(void)
{
    const char *assets = find_assets();
    char path[1200];
    McError err;

    if (assets == NULL) {
        puts("SKIP high mesh (no assets: set HIGH_ASSETS or MC_ASSETS, `make high-data`)");
        return 0;
    }
    snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
    blocks = hb_load(path);
    check(blocks != NULL, "blocks.json loads");
    if (blocks == NULL) return 1;
    mesher = hm_create(assets, blocks);
    check(mesher != NULL, "mesher");
    mc_error_clear(&err);
    world = mc_world_create(-64, 384, &err);
    check(world != NULL, "world");
    if (mesher == NULL || world == NULL) return 1;

    test_blocks();
    test_cube_and_culling();
    test_shapes();
    test_uv_and_atlas();
    test_light();
    test_smooth_light();
    test_tint_and_fluid();
    test_glass();
    test_light_floor();
    test_unloaded_neighbour();
    test_empty_section();
    test_light_hash();
    test_entity_boxes();
    test_standins();
    test_wall_torch_lean();
    test_world_states();
    test_variant_random();
    test_audit_all();

    mc_world_destroy(world);
    hm_destroy(mesher);
    hb_free(blocks);
    if (failures != 0) {
        fprintf(stderr, "%d high mesh checks failed\n", failures);
        return 1;
    }
    puts("high mesh tests passed");
    return 0;
}

#endif
