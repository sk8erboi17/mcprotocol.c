/* HIGH falling block tests: the FALLING BLOCKS region of render.m (FallingBlockRenderer). The block state id
 * of the add entity data field, the model origin (entity position translated by -0.5, 0, -0.5), the block
 * position of the light (BlockPos.containing(x, bb.maxY, z)), shouldRender, and the emitted model of a few
 * states (every face drawn, the light given, the layer chosen). The client tick of the entity is the remote
 * entity oracle case set (falling_block_* in tests/fixtures/world/remote.trace, replayed by medium_remote_test).
 * Needs the Mojang assets at run time (HIGH_ASSETS or ./assets, `make high-data`); the model part is
 * skipped without. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE
int main(void) { puts("SKIP high falling (MEDIUM unavailable on this target)"); return 0; }
#else

static int failures, checks;

static void check(int ok, const char *what)
{
    checks++;
    if (!ok) { fprintf(stderr, "FAIL high falling: %s\n", what); failures++; }
}

static void near(double a, double b, double eps, const char *what)
{
    checks++;
    if (fabs(a - b) > eps) { fprintf(stderr, "FAIL high falling: %s: %.9g, expected %.9g\n", what, a, b); failures++; }
}

static size_t put_varint(unsigned char *p, uint32_t v)
{
    size_t n = 0;

    while (v >= 0x80U) { p[n++] = (unsigned char)(v | 0x80U); v >>= 7; }
    p[n++] = (unsigned char)v;
    return n;
}

static size_t put_double(unsigned char *p, double d)
{
    uint64_t bits;
    int i;

    memcpy(&bits, &d, 8);
    for (i = 0; i < 8; i++) p[i] = (unsigned char)(bits >> (56 - 8 * i));
    return 8;
}

/* a ClientboundAddEntityPacket */
static size_t add_packet(unsigned char *p, int32_t id, int32_t type, const double pos[3], int moving, int32_t data)
{
    size_t n = 0;
    int i;

    n += put_varint(p + n, (uint32_t)id);
    for (i = 0; i < 16; i++) p[n++] = (unsigned char)(0xA0 + i);
    n += put_varint(p + n, (uint32_t)type);
    for (i = 0; i < 3; i++) n += put_double(p + n, pos[i]);
    if (!moving) {
        p[n++] = 0;                                 /* LpVec3.ZERO */
    } else {
        static const unsigned char lp[6] = {0x01, 0x40, 0x00, 0x08, 0x00, 0x10};

        memcpy(p + n, lp, 6); n += 6;               /* no continuation bit */
    }
    p[n++] = 0; p[n++] = 64; p[n++] = 0;            /* xRot, yRot, yHeadRot */
    n += put_varint(p + n, (uint32_t)data);
    return n;
}

static void bounds(const HVertexBuf *b, double lo[3], double hi[3])
{
    size_t i;

    lo[0] = lo[1] = lo[2] = 1e9; hi[0] = hi[1] = hi[2] = -1e9;
    for (i = 0; i < b->count; i++) {
        double v[3] = {hv_x(b, &b->v[i]), hv_y(b, &b->v[i]), hv_z(b, &b->v[i])};
        int k;

        for (k = 0; k < 3; k++) { if (v[k] < lo[k]) lo[k] = v[k]; if (v[k] > hi[k]) hi[k] = v[k]; }
    }
}

static const char *find_assets(void)
{
    static char path[1024];
    const char *candidates[3] = {getenv("HIGH_ASSETS"), "assets", getenv("MC_ASSETS")};
    int i;

    for (i = 0; i < 3; i++) {
        char probe[1100];
        FILE *f;

        if (candidates[i] == NULL || candidates[i][0] == '\0') continue;
        snprintf(probe, sizeof(probe), "%s/reports/blocks.json", candidates[i]);
        if ((f = fopen(probe, "rb")) != NULL) { fclose(f); snprintf(path, sizeof(path), "%s", candidates[i]); return path; }
    }
    return NULL;
}

static void test_packet(void)
{
    unsigned char buf[128];
    double pos[3] = {1.5, 64.0, -3.5};
    FbAdd fa;
    size_t n;

    n = add_packet(buf, 5, HM_ET_FALLING_BLOCK, pos, 0, 12345);   /* a two byte varint */
    check(fb_parse_add(buf, n, &fa) && fa.id == 5 && fa.type == 52 && fa.data == 12345, "add packet: id, type, data");
    near(fa.pos[0], 1.5, 0, "add packet x"); near(fa.pos[1], 64.0, 0, "add packet y"); near(fa.pos[2], -3.5, 0, "add packet z");
    n = add_packet(buf, 300, HM_ET_FALLING_BLOCK, pos, 1, 127);   /* a moving entity: LpVec3 of 6 bytes */
    check(fb_parse_add(buf, n, &fa) && fa.id == 300 && fa.data == 127, "add packet with a velocity");
    n = add_packet(buf, 5, HM_ET_FALLING_BLOCK, pos, 0, 0);
    check(fb_parse_add(buf, n, &fa) && fa.data == 0, "a zero data field");
    check(!fb_parse_add(buf, 20, &fa), "a truncated packet is refused");
}

static void test_numbers(void)
{
    double pos[3] = {1.5, 64.25, -3.5}, o[3];
    int bp[3];

    fb_model_origin(pos, o);
    near(o[0], 1.0, 0, "model origin x = x - 0.5"); near(o[1], 64.25, 0, "model origin y = y"); near(o[2], -4.0, 0, "model origin z = z - 0.5");
    fb_block_pos(1.5, 64.25 + 0.98, -3.5, bp);
    check(bp[0] == 1 && bp[1] == 65 && bp[2] == -4, "the light block is the one of bb.maxY");
    fb_block_pos(-0.25, 69.98, 0.5, bp);
    check(bp[0] == -1 && bp[1] == 69 && bp[2] == 0, "BlockPos.containing floors negative coordinates");
    check(fb_should_render(100, 0) && fb_should_render(100, 101) && !fb_should_render(100, 100), "shouldRender hides the state already placed");
}

static void fresh(HVertexBuf *b)
{
    free(b->v);
    memset(b, 0, sizeof(*b));
    b->origin[0] = 8; b->origin[1] = 64; b->origin[2] = 16;
}

static size_t emit(HMesher *m, int st, const double pos[3], const int seed[3], const uint8_t sky[27], const uint8_t blk[27],
    HVertexBuf *solid, HVertexBuf *trans)
{
    size_t q;

    pthread_mutex_lock(&m->lock);
    q = fb_emit(m, st, pos, seed, sky, blk, solid, trans);
    pthread_mutex_unlock(&m->lock);
    return q;
}

static void test_models(HMesher *m, HBlocks *blocks)
{
    uint8_t sky[27], blk[27];
    double pos[3] = {10.5, 70.0, 20.5};
    int seed[3] = {10, 70, 20}, i;
    HVertexBuf solid, trans;
    double lo[3], hi[3];
    size_t q;

    memset(sky, 15, sizeof(sky));
    memset(blk, 0, sizeof(blk));
    memset(&solid, 0, sizeof(solid)); memset(&trans, 0, sizeof(trans));
    fresh(&solid); fresh(&trans);
    /* sand: a full cube, all six faces (no neighbour culls any), from (x - 0.5, y, z - 0.5) to (x + 0.5, y + 1, z + 0.5) */
    q = emit(m, hb_find(blocks, "minecraft:sand", NULL), pos, seed, sky, blk, &solid, &trans);
    check(q == 6U && solid.count == 24U && trans.count == 0U, "sand: six faces in the solid layer");
    bounds(&solid, lo, hi);
    near(lo[0], 10.0, 1.0 / 512.0, "sand min x"); near(hi[0], 11.0, 1.0 / 512.0, "sand max x");
    near(lo[1], 70.0, 1.0 / 512.0, "sand min y"); near(hi[1], 71.0, 1.0 / 512.0, "sand max y");
    near(lo[2], 20.0, 1.0 / 512.0, "sand min z"); near(hi[2], 21.0, 1.0 / 512.0, "sand max z");
    /* the top face is full bright, the bottom shaded (the cardinal lighting of the level) */
    {
        int top = -1, bottom = -1;

        for (i = 0; i + 4 <= (int)solid.count; i += 4) {
            double y0 = hv_y(&solid, &solid.v[i]), y1 = hv_y(&solid, &solid.v[i + 2]);

            if (fabs(y0 - 71.0) < 0.01 && fabs(y1 - 71.0) < 0.01) top = i;
            if (fabs(y0 - 70.0) < 0.01 && fabs(y1 - 70.0) < 0.01) bottom = i;
        }
        check(top >= 0 && bottom >= 0 && solid.v[top].r == 255 && solid.v[bottom].r < solid.v[top].r, "top face full bright, bottom shaded");
        check(top >= 0 && solid.v[top].sky == 15 * 17 && solid.v[top].blk == 0, "the light of the cells around goes into the vertices");
    }
    /* the light comes from the cells around the block */
    fresh(&solid);
    memset(sky, 4, sizeof(sky)); memset(blk, 9, sizeof(blk));
    q = emit(m, hb_find(blocks, "minecraft:gravel", NULL), pos, seed, sky, blk, &solid, &trans);
    check(q == 6U && solid.v[0].sky == 4 * 17 && solid.v[0].blk == 9 * 17, "gravel: the light of the surroundings");
    /* an anvil facing east is a model of several boxes inside the unit cube; the base is on the entity's feet */
    fresh(&solid);
    memset(sky, 15, sizeof(sky)); memset(blk, 0, sizeof(blk));
    q = emit(m, hb_find(blocks, "minecraft:anvil", "facing=east"), pos, seed, sky, blk, &solid, &trans);
    check(q > 6U && trans.count == 0U, "anvil: several boxes, solid layer");
    bounds(&solid, lo, hi);
    check(lo[0] >= 10.0 - 0.003 && hi[0] <= 11.0 + 0.003 && lo[2] >= 20.0 - 0.003 && hi[2] <= 21.0 + 0.003, "anvil stays inside the unit cell");
    near(lo[1], 70.0, 1.0 / 512.0, "anvil base on the entity feet"); near(hi[1], 71.0, 1.0 / 512.0, "anvil top");
    /* glass: the translucent buffer gets the whole model (MovingBlockFeatureRenderer forceTranslucent) */
    fresh(&solid);
    q = emit(m, hb_find(blocks, "minecraft:white_stained_glass", NULL), pos, seed, sky, blk, &solid, &trans);
    check(q == 6U && solid.count == 0U && trans.count == 24U, "stained glass: six faces in the translucent buffer");
    /* no model: air and water draw nothing */
    fresh(&solid); fresh(&trans);
    check(emit(m, 0, pos, seed, sky, blk, &solid, &trans) == 0U, "air draws nothing");
    check(emit(m, hb_find(blocks, "minecraft:water", "level=0"), pos, seed, sky, blk, &solid, &trans) == 0U, "water draws nothing");
    free(solid.v); free(trans.v);
}

int main(void)
{
    const char *assets = find_assets();
    char path[1200];
    HBlocks *blocks;
    HMesher *m;

    test_packet();
    test_numbers();
    if (assets == NULL) {
        puts("SKIP high falling models (no assets: set HIGH_ASSETS or MC_ASSETS, `make high-data`)");
    } else {
        snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
        blocks = hb_load(path);
        check(blocks != NULL, "blocks.json loads");
        m = blocks != NULL ? hm_create(assets, blocks) : NULL;
        check(m != NULL, "mesher");
        if (m != NULL) test_models(m, blocks);
    }
    if (failures != 0) { fprintf(stderr, "high falling: %d of %d checks FAILED\n", failures, checks); return 1; }
    printf("high falling: %d checks passed\n", checks);
    return 0;
}

#endif
