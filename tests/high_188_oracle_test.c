/* Compares the 1.8.8 bake and section mesher of render.m with the vanilla classes
 * (tools/render188_gen/oracle.sh writes the input file; needs Java, the 1.8.8
 * reference and assets188, so it is not part of `make test`). */
#define RENDER_NO_METAL 1
#include "../render.m"

static const uint8_t *in, *in_end;
static long failures, checks;

static int64_t be(int n)
{
    uint64_t v = 0;

    if (in + n > in_end) { fprintf(stderr, "truncated oracle\n"); exit(2); }
    for (int i = 0; i < n; i++) v = v << 8 | *in++;
    if (n < 8 && (v >> (n * 8 - 1) & 1U) != 0U) v |= ~0ULL << (n * 8);
    return (int64_t)v;
}

static float bef(void) { uint32_t u = (uint32_t)be(4); float f; memcpy(&f, &u, 4); return f; }

static void fail(const char *what, const char *where)
{
    if (failures++ < 25) fprintf(stderr, "FAIL %s: %s\n", where, what);
}

static bool near(float a, float b) { return fabsf(a - b) <= 2.0e-4f; }

typedef struct { float pos[3], u, v; uint8_t rgba[4]; int blk, sky; } Vertex;

int main(int argc, char **argv)
{
    size_t size = 0;
    uint8_t *data = argc > 2 ? (uint8_t *)read_file(argv[2], &size) : NULL;
    R188Mesher *r;
    int nstates, sections, nsprites;
    char **names;
    const uint8_t *body;
    int *map;
    long vertices = 0, quads = 0;

    if (data == NULL) { fprintf(stderr, "usage: %s ASSETS ORACLE.bin\n", argv[0]); return 2; }
    r = r188_mesher_create(argv[1]);
    if (r == NULL) return 2;
    in = data;
    in_end = data + size;
    (void)be(4);
    /* the sprite names are at the end: find them by walking back over a first pass is not possible, so the
     * vertices are kept by sprite number and the names are matched afterwards */
    nstates = (int)be(4);
    body = in;
    (void)body;
    names = calloc(4096, sizeof(*names));
    map = malloc(4096 * sizeof(*map));
    for (int i = 0; i < 4096; i++) map[i] = -1;

    for (int s = 0; s < nstates; s++) {
        int id = (int)be(2), index = (int)be(4), missing = (int)be(1), alts = (int)be(1);
        const R188Baked *b = r188_baked(r, id, index);
        char where[160];

        snprintf(where, sizeof(where), "%s state %d", R188_BLOCKS[id].name, index);
        if (missing) { if (b != NULL && b->nalt != 0) fail("vanilla has no model", where); }
        else if (b == NULL || b->nalt != alts) fail("number of alternatives", where);
        for (int a = 0; a < alts; a++) {
            int weight = (int)be(4), ao = (int)be(1), n = (int)be(4);
            const R188Model *m = !missing && b != NULL && a < b->nalt ? &b->alt[a] : NULL;

            if (m != NULL && (m->weight != weight || m->ao != (ao != 0))) fail("weight or ambient occlusion flag", where);
            if (m != NULL && m->n != n) { fail("number of quads", where); m = NULL; }
            for (int q = 0; q < n; q++) {
                int cull = (int)be(1), face = (int)be(1), tint = (int)be(1);
                const R188Quad *mine = m != NULL ? &m->q[q] : NULL;

                quads++;
                if (mine != NULL && (mine->cull != cull || mine->face != face || mine->tint != tint)) fail("cull, face or tint", where);
                for (int v = 0; v < 4; v++) {
                    float p[3] = {bef(), bef(), bef()}, u, t;
                    int shade = (int)be(1) & 255, sprite;

                    u = bef();
                    t = bef();
                    if (mine == NULL) continue;
                    checks++;
                    sprite = (int)((u + 0.5f) / 2.0f);
                    for (int k = 0; k < 3; k++) if (!near(mine->p[v][k], p[k])) { fail("position", where); break; }
                    if (shade != mine->shade) fail("shade", where);
                    if (!near((u - (float)(sprite * 2)) * 16.0f / 16.0f, mine->uv[v][0] / 16.0f) || !near(t, mine->uv[v][1] / 16.0f)) fail("uv", where);
                    if (map[sprite] < 0) map[sprite] = mine->sprite;
                    else if (map[sprite] != mine->sprite) fail("sprite", where);
                }
            }
        }
    }
    sections = (int)be(4);
    for (int s = 0; s < sections; s++) {
        R188Cache *c = calloc(1, sizeof(*c));
        HMesh mesh = {0};
        size_t at[HM_LAYERS] = {0};
        char where[200];

        c->x0 = (int)be(4);
        c->y0 = (int)be(4);
        c->z0 = (int)be(4);
        for (int i = 0; i < R1_CELLS; i++) c->st[i] = (uint16_t)be(2);
        for (int i = 0; i < R1_CELLS; i++) c->sky[i] = (uint8_t)be(1);
        for (int i = 0; i < R1_CELLS; i++) c->blk[i] = (uint8_t)be(1);
        for (int i = 0; i < R1N * R1N; i++) c->biome[i] = (uint8_t)be(1);
        c->top = 15;
        c->npots = (int)be(4);
        for (int i = 0; i < c->npots; i++) { c->pots[i].cell = (int16_t)be(2); c->pots[i].item = (int16_t)be(2); c->pots[i].damage = (int16_t)be(2); }
        memset(c->mixed, 0xff, sizeof(c->mixed));
        r188_mesh_cache(r, c, &mesh);
        for (int y = 0; y < 16; y++) for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) {
            int layer = (int)be(1), n = (int)be(4), st = c->st[RI(x, y, z)];
            const R188Block *b = r1_block(st);
            HVertexBuf *buf = &mesh.layer[b->layer];
            long before = failures;

            snprintf(where, sizeof(where), "section %d cell %d %d %d %s:%d", s, x, y, z, b->name, st & 15);
            if ((layer == 0) != (b->layer == HM_SOLID) || (layer == 3) != (b->layer == HM_TRANSLUCENT)) fail("layer", where);
            for (int v = 0; v < n; v++) {
                Vertex e;
                HVertex want;
                const HVertex *got;
                int sprite;
                const Sprite *sp;

                e.pos[0] = bef(); e.pos[1] = bef(); e.pos[2] = bef();
                for (int k = 0; k < 4; k++) e.rgba[k] = (uint8_t)be(1);
                e.u = bef();
                e.v = bef();
                e.blk = (int)be(2);
                e.sky = (int)be(2);
                vertices++;
                if (failures != before) continue;
                if (at[b->layer] >= buf->count) { fail("too few vertices", where); continue; }
                got = &buf->v[at[b->layer]++];
                sprite = (int)((e.u + 0.5f) / 2.0f);
                if (map[sprite] < 0) { const char *f = strstr(b->name, "lava") ? "lava" : "water"; (void)f; }
                sp = &r->m->sprites[map[sprite] < 0 ? 0 : map[sprite]];
                if (map[sprite] < 0) {
                    /* only the fluid renderer uses its sprites */
                    int candidates[4] = {r->water_still, r->water_flow, r->lava_still, r->lava_flow};

                    for (int k = 0; k < 4; k++) {
                        const Sprite *q = &r->m->sprites[candidates[k]];
                        if ((float)got->u / 65535.0f >= q->u0 - 1e-4f && (float)got->u / 65535.0f <= q->u1 + 1e-4f
                            && (float)got->v / 65535.0f >= q->v0 - 1e-4f && (float)got->v / 65535.0f <= q->v1 + 1e-4f) map[sprite] = candidates[k];
                    }
                    if (map[sprite] < 0) { fail("fluid sprite", where); continue; }
                    sp = &r->m->sprites[map[sprite]];
                }
                r1_vertex(buf, &want, (double)c->x0 + (double)e.pos[0], (double)c->y0 + (double)e.pos[1], (double)c->z0 + (double)e.pos[2], sp,
                    (e.u - (float)(sprite * 2)) * 16.0f, e.v * 16.0f, 0, e.sky << 16 | e.blk);
                checks++;
                if (abs(got->x - want.x) > 1 || abs(got->y - want.y) > 1 || abs(got->z - want.z) > 1) {
                    char text[200];

                    snprintf(text, sizeof(text), "vertex position %d of %d: %.3f %.3f %.3f, vanilla %.3f %.3f %.3f; actual %d", v, n, got->x / 512.0,
                        got->y / 512.0, got->z / 512.0, (double)e.pos[0], (double)e.pos[1], (double)e.pos[2], r1_actual(c, x, y, z));
                    fail(text, where);
                }
                else if (abs(got->u - want.u) > 2 || abs(got->v - want.v) > 2) fail("vertex uv", where);
                else if (got->sky != want.sky || got->blk != want.blk) {
                    char text[120];
                    snprintf(text, sizeof(text), "light of vertex %d/%d %d %d, vanilla %d %d; world y %d", v, n, got->sky, got->blk, want.sky, want.blk, c->y0 + y);
                    fail(text, where);
                } else if (got->r != e.rgba[0] || got->g != e.rgba[1] || got->b != e.rgba[2] || e.rgba[3] != 255) {
                    char text[120];
                    snprintf(text, sizeof(text), "colour %d %d %d, vanilla %d %d %d", got->r, got->g, got->b, e.rgba[0], e.rgba[1], e.rgba[2]);
                    fail(text, where);
                } else if (b->layer == HM_CUTOUT && (got->a == 255) != (layer == 1)) fail("mipmaps of the cutout layer", where);
            }
            if (failures != before) {
                /* stay in step with the next block: count what the block drew on its own */
                fprintf(stderr, "  (section %d abandoned; neighbours", s);
                for (int d = 0; d < 6; d++) {
                    int o = c->st[RI(x + DV[d][0], y + DV[d][1], z + DV[d][2])];

                    fprintf(stderr, " %s:%d", r1_block(o)->name, o & 15);
                }
                fprintf(stderr, ")\n");
                for (int rest = y * 256 + z * 16 + x + 1; rest < 4096; rest++) { (void)be(1); in += be(4) * 28; }
                y = z = x = 16;
            }
        }
        for (int l = 0; l < HM_LAYERS && failures == 0; l++) if (at[l] != mesh.layer[l].count) fail("extra vertices", "section");
        hm_mesh_free(&mesh);
        free(c);
    }
    nsprites = (int)be(4);
    for (int i = 0; i < nsprites; i++) {
        int len = (int)be(2);
        char name[200];

        snprintf(name, sizeof(name), "%.*s", len, (const char *)in);
        in += len;
        if (map[i] >= 0 && strcmp(r->m->sprites[map[i]].name, name) != 0) fail(r->m->sprites[map[i]].name, name);
    }
    printf("1.8.8 oracle: %d states, %ld quads, %d sections, %ld vertices, %ld checks, %ld failures\n", nstates, quads, sections, vertices, checks, failures);
    free(names);
    free(map);
    r188_mesher_destroy(r);
    free(data);
    return failures != 0;
}
