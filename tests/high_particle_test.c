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
    test_tick_and_mesh();
    test_limit();
    if (fails) return 1;
    puts("high particle: ok");
    return 0;
}
