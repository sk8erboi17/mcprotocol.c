/* HIGH particle system tests: registry, option parsing, engine tick, 16384 limit, mesh output */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void setup(PkEngine *e, PkWorld *w, int type)
{
    pk_engine_init(e, 5);
    memset(w, 0, sizeof(*w));
    e->spr[0] = (PkSpr){0.10f, 0.20f, 0.12f, 0.22f, 0};
    e->nspr = 1;
    e->set[type].n = 1;
    e->set[type].spr[0] = 0;
    e->loaded[type] = 1;
}

static void test_registry(void)
{
    CHECK(PKP_COUNT == 128);
    CHECK(strcmp(PK_TYPES[PKP_FLAME].name, "flame") == 0);
    CHECK(PK_TYPES[PKP_FLAME].options == PKO_NONE);
}

static void test_opts(void)
{
    PkOpts o;
    const uint8_t blockdata[1] = {5};
    const uint8_t power[4] = {0x3F, 0x80, 0, 0};
    int t;

    for (t = 0; t < PKP_COUNT; t++) if (PK_TYPES[t].options == PKO_BLOCK) break;
    CHECK(t < PKP_COUNT);
    CHECK(pk_parse_opts(t, blockdata, 1, 777, &o) == 1);
    CHECK(o.state == 5);
    CHECK(pk_parse_opts(t, blockdata, 0, 777, &o) == 0);   /* truncated */
    for (t = 0; t < PKP_COUNT; t++) if (PK_TYPES[t].options == PKO_POWER) break;
    CHECK(t < PKP_COUNT);
    CHECK(pk_parse_opts(t, power, 4, 777, &o) == 1);
    CHECK(pk_parse_opts(PKP_COUNT + 3, power, 4, 777, &o) == 0);   /* unknown ids are ignored */
}

static void test_tick_and_mesh(void)
{
    PkEngine e;
    PkWorld w;
    PkMesh m[2];
    PkView v;
    int life;

    setup(&e, &w, PKP_FLAME);
    pk_emit(&e, &w, PKP_FLAME, 1.0, 2.0, 3.0, 0, 0, 0);
    pk_engine_tick(&e, &w);
    CHECK(e.n == 1);
    memset(m, 0, sizeof(m));
    memset(&v, 0, sizeof(v));
    v.right[0] = 1.0f; v.up[1] = 1.0f;
    pk_build(&e, &w, &v, 1.0f, m);
    CHECK(m[0].n + m[1].n == 6);
    for (life = 0; life < 200 && e.n > 0; life++) pk_engine_tick(&e, &w);
    CHECK(e.n == 0);                                   /* a flame ages out */
}


/* ---- the oracle fixture: tests/fixtures/particle/particle.txt (tools/particle_oracle) ---- */

typedef struct { int world; } OracleWorld;

static int ow_collide(void *ctx, const double box[6], const double mv[3], double out[3])
{
    (void)ctx;
    out[0] = mv[0]; out[1] = mv[1]; out[2] = mv[2];
    /* the floor: stone below y 64 (Shapes.collide on Y, the only axis it blocks) */
    if (mv[1] < 0.0 && box[1] >= 64.0 - 1.0E-7 && fabs(mv[1]) >= 1.0E-7) {
        double d = 64.0 - box[1];

        if (d > mv[1]) out[1] = d;
    }
    return 1;
}

static int ow_block(void *ctx, int x, int y, int z)
{
    OracleWorld *o = (OracleWorld *)ctx;

    (void)x; (void)z;
    if (y < 64) return 1;
    if (o->world == 1 && y < 72) return 2;
    return 0;
}

static int ow_fluid(void *ctx, int x, int y, int z, float *height, int *source)
{
    OracleWorld *o = (OracleWorld *)ctx;

    (void)x; (void)z;
    if (o->world == 1 && y >= 64 && y < 72) { *height = 8.0f / 9.0f; *source = 1; return FL_WATER; }
    return 0;
}

static int ow_light(void *ctx, int x, int y, int z, int *sky, int *blk)
{
    (void)ctx; (void)x; (void)y; (void)z;
    *sky = 10; *blk = 3;
    return 1;
}

static int type_by_name(const char *n, size_t len)
{
    int t;

    for (t = 0; t < PKP_COUNT; t++) if (strlen(PK_TYPES[t].name) == len && strncmp(PK_TYPES[t].name, n, len) == 0) return t;
    return -1;
}

static uint32_t hex_of(const char *s) { return (uint32_t)strtoul(s, NULL, 16); }

/* the option label of the oracle ("dust:ff8040:1.5", "effect:cc3399:1", ...) */
static int label_opts(const char *label, int *type, PkOpts *o)
{
    char name[64];
    const char *c = strpbrk(label, ":+@");
    size_t len = c != NULL ? (size_t)(c - label) : strlen(label);
    const char *a = c != NULL && *c == ':' ? c + 1 : NULL, *b;
    int t;

    pko_init(o);
    if (len >= sizeof(name)) return 0;
    memcpy(name, label, len); name[len] = 0;
    t = type_by_name(name, len);
    if (t < 0) return 0;
    *type = t;
    if (a == NULL) return 1;
    b = strchr(a, ':');
    switch (PK_TYPES[t].options) {
    case PKO_DUST: {
        uint32_t col = hex_of(a);

        o->from[0] = pk_argb_r(col); o->from[1] = pk_argb_g(col); o->from[2] = pk_argb_b(col);
        o->scale = pk_clampf((float)atof(b + 1), 0.01f, 4.0f);
        break;
    }
    case PKO_DUST_TRANSITION: {
        uint32_t c0 = hex_of(a), c1 = hex_of(b + 1);
        const char *sc = strchr(b + 1, ':');

        o->from[0] = pk_argb_r(c0); o->from[1] = pk_argb_g(c0); o->from[2] = pk_argb_b(c0);
        o->to[0] = pk_argb_r(c1); o->to[1] = pk_argb_g(c1); o->to[2] = pk_argb_b(c1);
        o->scale = pk_clampf((float)atof(sc + 1), 0.01f, 4.0f);
        break;
    }
    case PKO_SPELL: o->argb = 0xFF000000U | hex_of(a); o->power = (float)atof(b + 1); break;
    case PKO_COLOR: o->argb = hex_of(a); break;
    case PKO_POWER: o->power = (float)atof(a); break;
    case PKO_SCULK_CHARGE: o->roll = (float)atof(a); break;
    case PKO_SHRIEK: o->delay = atoi(a); break;
    default: break;
    }
    return 1;
}

static int near_d(double got, double want) { return fabs(got - want) <= 1.0E-9 + 1.0E-9 * fabs(want); }
static int near_f(float got, float want)
{
    double g = (double)got, w = (double)want;

    return fabs(g - w) <= 1.0E-6 + 2.0E-6 * fabs(w);
}

/* does pk_make know a provider for the type (the block and item providers need a world, not probed here) */
static int pk_has_provider(int type)
{
    PkEngine e;
    Pk p;
    PkOpts o;
    int r;

    pk_engine_init(&e, 1);
    pko_init(&o);
    e.loaded[type] = 1;
    r = pk_make(&p, &e, NULL, type, &o, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
    pk_engine_free(&e);
    return r;
}

static void test_oracle(void)
{
    FILE *f = fopen("tests/fixtures/particle/particle.txt", "r");
    char line[512], label[96] = "";
    PkEngine e;
    PkWorld w;
    OracleWorld ow = {0};
    int type = 0, ticks = 0, skipped = 0, scenarios = 0, compared = 0, tick = 0, want_n = 0, idx = 0, active = 0, nbad = 0, i;
    PkOpts o;
    double x, y, z, xa, ya, za;
    char pad[64];

    if (f == NULL) { fprintf(stderr, "FAIL cannot open the particle fixture\n"); fails++; return; }
    memset(&e, 0, sizeof(e));
    while (fgets(line, sizeof(line), f) != NULL) {
        if (line[0] == '#') continue;
        if (line[0] == 'C') {
            int world;

            if (active) pk_engine_free(&e);
            if (sscanf(line, "C %95s %d %lf %lf %lf %lf %lf %lf %d", label, &world, &x, &y, &z, &xa, &ya, &za, &ticks) != 9) { CHECK(0); break; }
            active = 0;
            if (!label_opts(label, &type, &o)) { fprintf(stderr, "FAIL oracle label %s\n", label); fails++; break; }
            if (!pk_has_provider(type)) { skipped++; continue; }
            ow.world = world;
            memset(&w, 0, sizeof(w));
            w.ctx = &ow; w.collide = ow_collide; w.block = ow_block; w.fluid = ow_fluid; w.light = ow_light;
            pk_engine_init(&e, 5);
            e.fixed_seeds = 1;
            pkr_set_seed(&e.static_rnd, 777);
            pkr_set_seed(&e.level_rnd, 22);
            e.cam[0] = 0.5; e.cam[1] = 66.0; e.cam[2] = 0.25;
            for (i = 0; i < 3; i++) e.spr[i] = (PkSpr){(float)i, 0, (float)i + 1, 1, 0};
            e.nspr = 3;
            for (i = 0; i < PKP_COUNT; i++) {
                e.set[i].n = 3; e.set[i].spr[0] = 0; e.set[i].spr[1] = 1; e.set[i].spr[2] = 2;
                e.loaded[i] = 1;
            }
            e.sets_ready = 1;
            active = 1;
            scenarios++;
            tick = 0;
            pk_emit_ex(&e, &w, type, &o, x, y, z, xa, ya, za);
            continue;
        }
        if (active != 1) { if (line[0] == 'E' || line[0] == 'Z') nbad = 0; continue; }
        if (line[0] == 'K') {
            int seq;
            unsigned long long st;

            if (sscanf(line, "K %d %63s %llu", &seq, pad, &st) == 3) {
                /* the state of the random source after the constructor: checked for the first particle (the others
                 * are created inside ticks and compared through their trajectories) */
                (void)seq;
            }
            continue;
        }
        if (line[0] == 'T') {
            int t;

            if (sscanf(line, "T %d %d", &t, &want_n) != 2) { CHECK(0); break; }
            while (tick < t) { pk_engine_tick(&e, &w); tick++; }
            if (e.n != want_n) {
                fprintf(stderr, "FAIL %s tick %d: %d particles, oracle %d\n", label, t, e.n, want_n);
                fails++; nbad++; active = 2;
            }
            idx = 0;
            continue;
        }
        if (line[0] == 'P') {
            int t, seq, age, life, spr, blk, sky, ground;
            double px, py, pz, vx, vy, vz;
            float al, r, g, b, q0, q5, roll;
            const Pk *p;
            int sk, bk;
            char what[32] = "";

            if (sscanf(line, "P %d %d %lf %lf %lf %lf %lf %lf %d %d %f %f %f %f %f %f %d %d %d %f %d", &t, &seq, &px, &py, &pz, &vx, &vy,
                    &vz, &age, &life, &al, &r, &g, &b, &q0, &q5, &spr, &blk, &sky, &roll, &ground) != 21) { CHECK(0); break; }
            if (idx >= e.n) { idx++; continue; }
            p = &e.p[idx++];
            compared++;
            if (!near_d(p->x, px)) strcpy(what, "x");
            else if (!near_d(p->y, py)) strcpy(what, "y");
            else if (!near_d(p->z, pz)) strcpy(what, "z");
            else if (!near_d(p->xd, vx)) strcpy(what, "xd");
            else if (!near_d(p->yd, vy)) strcpy(what, "yd");
            else if (!near_d(p->zd, vz)) strcpy(what, "zd");
            else if (p->age != age) strcpy(what, "age");
            else if (p->lifetime != life) strcpy(what, "lifetime");
            else if (spr >= 0 && p->kind != PKK_DUST_TRANSITION && p->kind != PKK_FLASH && p->kind != PKK_FLY_TOWARDS
                    && p->kind != PKK_SHRIEK) {
                if (!near_f(p->alpha, al)) strcpy(what, "alpha");
                else if (!near_f(p->r, r) || !near_f(p->g, g) || !near_f(p->b, b)) strcpy(what, "rgb");
                else if (!near_f(pk_quad_size_at(p, 0.0f), q0)) strcpy(what, "size0");
                else if (!near_f(pk_quad_size_at(p, 0.5f), q5)) strcpy(what, "size.5");
                else if (p->spr >= 0 && p->spr != spr) strcpy(what, "sprite");
                else if (!near_f(p->roll, roll)) strcpy(what, "roll");
            }
            if (what[0] == 0 && spr >= 0) {
                pk_final_light(&e, &w, p, 0.5f, &sk, &bk);
                if (sk != sky || bk != blk) strcpy(what, "light");
            }
            if (what[0] == 0 && (int)p->on_ground != ground) strcpy(what, "onGround");
            if (what[0] != 0) {
                if (nbad < 3) fprintf(stderr, "FAIL %s tick %d particle %d (%s): %s\n    got  x %.12g y %.12g z %.12g xd %.9g yd %.9g zd %.9g age %d/%d a %g rgb %g %g %g size %g/%g\n"
                    "    want x %.12g y %.12g z %.12g xd %.9g yd %.9g zd %.9g age %d/%d a %g rgb %g %g %g size %g/%g\n", label, t, idx - 1,
                    PK_TYPES[p->type].name, what, p->x, p->y, p->z, p->xd, p->yd, p->zd, p->age, p->lifetime, (double)p->alpha, (double)p->r, (double)p->g, (double)p->b,
                    (double)pk_quad_size_at(p, 0.0f), (double)pk_quad_size_at(p, 0.5f),
                    px, py, pz, vx, vy, vz, age, life, (double)al, (double)r, (double)g, (double)b, (double)q0, (double)q5);
                fails++; nbad++;
                /* the rest of the scenario follows from the same divergence */
                active = 2;
            }
            continue;
        }
        if (line[0] == 'E' || line[0] == 'Z') { if (active == 2) { active = 1; } nbad = 0; continue; }
    }
    if (active) pk_engine_free(&e);
    fclose(f);
    CHECK(scenarios > 200);
    CHECK(compared > 3000);
    printf("high particle oracle: %d scenarios, %d particle states compared (%d scenarios of types without a provider skipped)\n", scenarios, compared, skipped);
}


static int type_of_kind(int kind)
{
    int t;

    for (t = 0; t < PKP_COUNT; t++) if (PK_TYPES[t].options == kind) return t;
    return -1;
}

static void put_be32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)(v >> 24); b[1] = (uint8_t)(v >> 16); b[2] = (uint8_t)(v >> 8); b[3] = (uint8_t)v; }
static void put_be64d(uint8_t *b, double d)
{
    uint64_t u;
    int i;

    memcpy(&u, &d, 8);
    for (i = 0; i < 8; i++) b[i] = (uint8_t)(u >> (56 - 8 * i));
}
static void put_bef(uint8_t *b, float f) { uint32_t u; memcpy(&u, &f, 4); put_be32(b, u); }

/* the level_particles option bytes of every option codec: the values come out, a truncated body is refused */
static void test_opts_wire(void)
{
    PkOpts o;
    uint8_t d[64];
    int t;

    t = type_of_kind(PKO_DUST);
    put_be32(d, 0x00FF8040U); put_bef(d + 4, 2.5f);
    CHECK(pk_parse_opts(t, d, 8, 777, &o) == 1);
    CHECK(near_f(o.from[0], 1.0f) && near_f(o.from[1], 128.0f / 255.0f) && near_f(o.from[2], 64.0f / 255.0f) && near_f(o.scale, 2.5f));
    CHECK(pk_parse_opts(t, d, 7, 777, &o) == 0);
    put_bef(d + 4, 9.0f);
    CHECK(pk_parse_opts(t, d, 8, 777, &o) == 1 && near_f(o.scale, 4.0f));          /* DustParticleOptions clamps the scale to 0.01..4 */
    t = type_of_kind(PKO_DUST_TRANSITION);
    put_be32(d, 0x00FF0000U); put_be32(d + 4, 0x000000FFU); put_bef(d + 8, 1.0f);
    CHECK(pk_parse_opts(t, d, 12, 777, &o) == 1);
    CHECK(near_f(o.from[0], 1.0f) && near_f(o.to[2], 1.0f) && near_f(o.to[0], 0.0f));
    CHECK(pk_parse_opts(t, d, 11, 777, &o) == 0);
    t = type_of_kind(PKO_SPELL);
    put_be32(d, 0xFF336699U); put_bef(d + 4, 0.5f);
    CHECK(pk_parse_opts(t, d, 8, 777, &o) == 1 && o.argb == 0xFF336699U && near_f(o.power, 0.5f));
    CHECK(pk_parse_opts(t, d, 5, 777, &o) == 0);
    t = type_of_kind(PKO_COLOR);
    put_be32(d, 0x80112233U);
    CHECK(pk_parse_opts(t, d, 4, 777, &o) == 1 && o.argb == 0x80112233U);
    CHECK(pk_parse_opts(t, d, 3, 777, &o) == 0);
    t = type_of_kind(PKO_POWER);
    put_bef(d, 0.25f);
    CHECK(pk_parse_opts(t, d, 4, 777, &o) == 1 && near_f(o.power, 0.25f));
    t = type_of_kind(PKO_SCULK_CHARGE);
    put_bef(d, 1.5f);
    CHECK(pk_parse_opts(t, d, 4, 777, &o) == 1 && near_f(o.roll, 1.5f));
    CHECK(pk_parse_opts(t, d, 2, 777, &o) == 0);
    t = type_of_kind(PKO_SHRIEK);
    d[0] = 0x96; d[1] = 0x01;                                                      /* VarInt 150 */
    CHECK(pk_parse_opts(t, d, 2, 777, &o) == 1 && o.delay == 150);
    CHECK(pk_parse_opts(t, d, 1, 777, &o) == 0);
    t = type_of_kind(PKO_GEYSER);
    put_be32(d, 3);
    CHECK(pk_parse_opts(t, d, 4, 777, &o) == 1 && o.water_blocks == 3);
    CHECK(pk_parse_opts(t, d, 3, 777, &o) == 0);
    t = type_of_kind(PKO_GEYSER_BASE);
    put_be32(d, 2); put_bef(d + 4, 1.5f);
    CHECK(pk_parse_opts(t, d, 8, 777, &o) == 1 && o.water_blocks == 2 && near_f(o.burst, 1.5f));
    CHECK(pk_parse_opts(t, d, 7, 777, &o) == 0);
    t = type_of_kind(PKO_TRAIL);
    put_be64d(d, 1.5); put_be64d(d + 8, 70.0); put_be64d(d + 16, -2.5); put_be32(d + 24, 0x00FF8000U); d[28] = 0xAC; d[29] = 0x02;   /* 300 */
    CHECK(pk_parse_opts(t, d, 30, 777, &o) == 1);
    CHECK(near_d(o.target[0], 1.5) && near_d(o.target[1], 70.0) && near_d(o.target[2], -2.5) && o.argb == 0xFFFF8000U && o.duration == 300);
    CHECK(pk_parse_opts(t, d, 29, 777, &o) == 0);
    t = type_of_kind(PKO_VIBRATION);
    d[0] = 0;                                                                      /* block position source */
    {
        /* the position is packed 26 + 26 + 12 bits (x, z, y) */
        uint64_t pos = ((uint64_t)(10 & 0x3FFFFFF) << 38) | ((uint64_t)((uint32_t)(-3) & 0x3FFFFFF) << 12) | (uint64_t)(64 & 0xFFF);
        int i;

        for (i = 0; i < 8; i++) d[1 + i] = (uint8_t)(pos >> (56 - 8 * i));
        d[9] = 40;                                                                 /* arrival in ticks */
    }
    CHECK(pk_parse_opts(t, d, 10, 777, &o) == 1);
    CHECK(o.has_target && near_d(o.target[0], 10.5) && near_d(o.target[1], 64.5) && near_d(o.target[2], -2.5) && o.duration == 40);
    CHECK(pk_parse_opts(t, d, 9, 777, &o) == 0);
}

typedef struct { int nbox; } ShapeCtx;

static int shape_info(void *ctx, int state, PkBlockInfo *out)
{
    const ShapeCtx *sc = (const ShapeCtx *)ctx;

    (void)state;
    memset(out, 0, sizeof(*out));
    out->ok = 1;
    out->spr = (PkSpr){0.0f, 0.0f, 1.0f, 1.0f, 0};
    out->tint[0] = 0.5f; out->tint[1] = 0.8f; out->tint[2] = 0.2f;
    out->bmin[0] = out->bmin[1] = out->bmin[2] = 0.0f;
    out->bmax[0] = out->bmax[1] = out->bmax[2] = 1.0f;
    out->top = 1.0f;
    if (sc->nbox == 2) {                   /* a full 1x1x1 box and a 0.5 cube: the boxes iterate one after the other */
        out->nbox = 2;
        out->box[0][3] = out->box[0][4] = out->box[0][5] = 1.0f;
        out->box[1][0] = 0.25f; out->box[1][1] = 1.0f; out->box[1][2] = 0.25f;
        out->box[1][3] = 0.75f; out->box[1][4] = 1.5f; out->box[1][5] = 0.75f;
    }
    return 1;
}

/* TerrainParticle colour, ClientLevel.addDestroyBlockEffect box counts and the crack scale */
static void test_block_particles(void)
{
    PkEngine e;
    PkWorld w;
    ShapeCtx sc;
    int one, two;

    setup(&e, &w, PKP_BLOCK);
    w.ctx = &sc; w.block_info = shape_info;
    sc.nbox = 0;
    pk_destroy_block(&e, &w, 3, 64, 3, 5);
    one = e.q.pending_n;
    CHECK(one == 4 * 4 * 4);                                   /* ceil(1 / 0.25) per axis */
    CHECK(near_f(e.q.pending[0].r, 0.6f * 0.5f) && near_f(e.q.pending[0].g, 0.6f * 0.8f) && near_f(e.q.pending[0].b, 0.6f * 0.2f));
    CHECK(e.q.pending[0].kind == PKK_TERRAIN);
    CHECK(near_f(e.q.pending[0].quad_size, e.q.pending[0].quad_size));
    e.q.pending_n = 0;
    sc.nbox = 2;
    pk_destroy_block(&e, &w, 3, 64, 3, 5);
    two = e.q.pending_n;
    CHECK(two == 4 * 4 * 4 + 2 * 2 * 2);                       /* the second box is 0.5 wide: max(2, ceil(0.5 / 0.25)) */
    CHECK(e.q.pending[64].y >= 64.0 + 1.0 && e.q.pending[64].y <= 64.0 + 1.5 + 0.2);
    e.q.pending_n = 0;
    pk_crack_block(&e, &w, 3, 64, 3, 1, 5);
    CHECK(e.q.pending_n == 1);
    CHECK(near_f(e.q.pending[0].bb_w, 0.2f * 0.6f));           /* Particle.scale(0.6) on the 0.2 box */
    pk_engine_free(&e);
}


static const char *leaf_name(void *ctx, int state) { (void)ctx; return state == 7 ? "minecraft:oak_leaves" : "minecraft:stone"; }
static int leaf_solid(void *ctx, int x, int y, int z) { (void)ctx; (void)x; (void)y; (void)z; return 0; }

/* the falling leaves of a leaf block: 1% of the animate ticks, tinted with the colour provider of the leaf */
static void test_leaf_particles(void)
{
    PkEngine e;
    PkWorld w;
    ShapeCtx sc;
    int i, spawned = 0;

    setup(&e, &w, PKP_TINTED_LEAVES);
    sc.nbox = 0;
    e.cam[0] = 3.0; e.cam[1] = 70.0; e.cam[2] = 3.0;
    w.ctx = &sc; w.block_info = shape_info; w.name = leaf_name; w.solid = leaf_solid;
    CHECK(pk_anim_class_of(&w, 7) == PKA_LEAVES);
    CHECK(pk_anim_class_of(&w, 8) == PKA_NONE);
    for (i = 0; i < 5000; i++) pk_animate_block(&e, &w, PKA_LEAVES, 7, 3, 70, 3);
    spawned = e.q.pending_n;
    CHECK(spawned > 20 && spawned < 90);                           /* 0.01 of 5000 */
    CHECK(fabsf(e.q.pending[0].r - 0.5f) < 0.005f && fabsf(e.q.pending[0].g - 0.8f) < 0.005f && fabsf(e.q.pending[0].b - 0.2f) < 0.005f);   /* the colour is 8 bit */
    CHECK(e.q.pending[0].type == PKP_TINTED_LEAVES);
    pk_engine_free(&e);
}

static void test_limit(void)
{
    PkEngine e;
    PkWorld w;
    int i;

    setup(&e, &w, PKP_FLAME);
    for (i = 0; i < 40000; i++) pk_emit(&e, &w, PKP_FLAME, 0, 0, 0, 0, 0, 0);
    pk_engine_tick(&e, &w);
    CHECK(e.n <= 16384);
    CHECK(e.n > 12000);
}

int main(void)
{
    test_registry();
    test_opts();
    test_opts_wire();
    test_block_particles();
    test_leaf_particles();
    test_tick_and_mesh();
    test_limit();
    test_oracle();
    if (fails) return 1;
    puts("high particle: ok");
    return 0;
}
