/* HIGH weather tests: the biome climate table, Biome.getPrecipitationAt (the height adjusted temperature with
 * its SimplexNoise, the frozen modifier), BiomeManager.getBiome, the rain and snow column instances and their
 * quads and the lightning bolt quads against tests/fixtures/weather/weather.txt (tools/weather_oracle runs
 * Mojang's 26.3 classes), plus the packets (registry, chunks, chunk_biomes, lightning entities), the
 * LightningBolt client tick with the sky flash, and the column scan over a MEDIUM world. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high weather (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high weather: %s\n", what);
        failures++;
    }
}

static void check_near_d(double got, double want, double tol, const char *what, long line)
{
    if (isnan(got) && isnan(want)) return;           /* the column under the camera: 0 / 0 in both */
    if (!(fabs(got - want) <= tol)) {
        fprintf(stderr, "FAIL high weather: %s at line %ld: got %.9g want %.9g\n", what, line, got, want);
        failures++;
    }
}

#define check_near(g, w, t, what, l) check_near_d((double)(g), (double)(w), (double)(t), (what), (l))

static WxClimate climate_of(const char *name)
{
    WxClimate c = {1, 0.8f, 0};
    const WxBiomeDef *d = wx_def_by_name(name + (strncmp(name, "minecraft:", 10) == 0 ? 10 : 0));

    if (d != NULL) { c.hasPrecip = d->hasPrecip; c.temp = d->temp; c.frozen = d->frozen; }
    else check(false, "biome of the fixture missing in the table");
    return c;
}

static int hash_biome(void *ud, int qx, int qy, int qz)
{
    int n = *(int *)ud;
    int32_t h = (int32_t)((uint32_t)qx * 73856093U) ^ (int32_t)((uint32_t)qy * 19349663U) ^ (int32_t)((uint32_t)qz * 83492791U);
    int m = h % n;

    return m < 0 ? m + n : m;
}

static void test_fixture(void)
{
    FILE *f = fopen("tests/fixtures/weather/weather.txt", "r");
    char line[512];
    long ln = 0;
    int nb = 0, np = 0, nz = 0, nr = 0, nl = 0;
    int biomeCount = (int)(sizeof(wx_biome_defs) / sizeof(wx_biome_defs[0]));
    WxVert *bolt = malloc(sizeof(WxVert) * WX_BOLT_VERTS);

    if (f == NULL || bolt == NULL) { check(false, "fixture"); return; }
    while (fgets(line, sizeof(line), f) != NULL) {
        ln++;
        if (line[0] == 'B') {
            char name[96], mod[16];
            int hp;
            float t;

            if (sscanf(line, "B %95s %d %f %15s", name, &hp, &t, mod) == 4) {
                WxClimate c = climate_of(name);

                check(c.hasPrecip == hp, "B hasPrecipitation");
                check_near(c.temp, t, 1e-7, "B temperature", ln);
                check(c.frozen == (strcmp(mod, "frozen") == 0), "B modifier");
                nb++;
            }
        } else if (line[0] == 'P') {
            char name[96];
            int x, y, z, sea, p;
            float t;

            if (sscanf(line, "P %95s %d %d %d %d %d %f", name, &x, &y, &z, &sea, &p, &t) == 7) {
                WxClimate c = climate_of(name);

                check_near(wx_height_temperature(&c, x, y, z, sea), t, 2e-6, "P temperature", ln);
                if (wx_climate_precip(&c, x, y, z, sea) != p) {
                    fprintf(stderr, "FAIL high weather: P precipitation at line %ld (%s %d %d %d)\n", ln, name, x, y, z);
                    failures++;
                }
                np++;
            }
        } else if (line[0] == 'Z') {
            long long seed;
            int x, y, z, want, got;

            if (sscanf(line, "Z %lld %d %d %d %d", &seed, &x, &y, &z, &want) == 5) {
                got = wx_zoom_biome((int64_t)seed, x, y, z, hash_biome, &biomeCount);
                if (got != want) {
                    fprintf(stderr, "FAIL high weather: Z biome at line %ld: got %d want %d\n", ln, got, want);
                    failures++;
                }
                nz++;
            }
        } else if (line[0] == 'R') {
            char kind[8];
            int x, z, bottom, top, radius, light, i;
            long long ticks;
            float partial, intensity;
            double cx, cy, cz;
            WxInst in;
            WxVert v[4];

            if (sscanf(line, "R %7s %d %d %d %d %lld %f %d %lf %lf %lf %d %f", kind, &x, &z, &bottom, &top, &ticks, &partial, &light, &cx, &cy, &cz,
                    &radius, &intensity) != 13) continue;
            if (strcmp(kind, "rain") == 0) {
                wx_inst_rain(&in, ticks, x, bottom, top, z, (light >> 20) & 15, (light >> 4) & 15, partial);
                wx_inst_quad(&in, cx, cy, cz, 1.0f, radius, intensity, v);
            } else {
                wx_inst_snow(&in, ticks, x, bottom, top, z, (light >> 20) & 15, (light >> 4) & 15, partial);
                wx_inst_quad(&in, cx, cy, cz, 0.8f, radius, intensity, v);
            }
            for (i = 0; i < 4; i++) {
                float vx, vy, vz, u, w;
                int argb, packed;

                if (fgets(line, sizeof(line), f) == NULL) break;
                ln++;
                if (sscanf(line, " %f %f %f %f %f %d %d", &vx, &vy, &vz, &u, &w, &argb, &packed) != 7) { check(false, "R vertex line"); break; }
                check_near(v[i].p[0], vx, 2e-5 * (1.0 + fabs((double)vx)), "R x", ln);
                check_near(v[i].p[1], vy, 2e-5 * (1.0 + fabs((double)vy)), "R y", ln);
                check_near(v[i].p[2], vz, 2e-5 * (1.0 + fabs((double)vz)), "R z", ln);
                check_near(v[i].uv[0], u, 2e-5 * (1.0 + fabs((double)u)), "R u", ln);
                check_near(v[i].uv[1], w, 2e-5 * (1.0 + fabs((double)w)), "R v", ln);
                check_near((double)(int)floorf(v[i].c[3] * 255.0f + 0.5f), (double)((unsigned)argb >> 24), 1.0, "R alpha", ln);
                check((int)v[i].l[0] == ((packed >> 20) & 15) && (int)v[i].l[1] == ((packed >> 4) & 15), "R light");
            }
            nr++;
        } else if (line[0] == 'L') {
            long long seed;
            int quads, i, n;

            if (sscanf(line, "L %lld %d", &seed, &quads) != 2) continue;
            n = wx_bolt_geometry((int64_t)seed, 0.0f, 0.0f, 0.0f, bolt);
            check(n == quads * 4 && n == WX_BOLT_VERTS, "L vertex count");
            for (i = 0; i < n; i++) {
                float vx, vy, vz;
                int r, g, b, a;

                if (fgets(line, sizeof(line), f) == NULL) break;
                ln++;
                if (sscanf(line, " %f %f %f %d %d %d %d", &vx, &vy, &vz, &r, &g, &b, &a) != 7) { check(false, "L vertex line"); break; }
                check_near(bolt[i].p[0], vx, 1e-5, "L x", ln);
                check_near(bolt[i].p[1], vy, 1e-5, "L y", ln);
                check_near(bolt[i].p[2], vz, 1e-5, "L z", ln);
                check((int)floorf(bolt[i].c[0] * 255.0f + 0.5f) == r && (int)floorf(bolt[i].c[1] * 255.0f + 0.5f) == g &&
                    (int)floorf(bolt[i].c[2] * 255.0f + 0.5f) == b && (int)floorf(bolt[i].c[3] * 255.0f + 0.5f) == a, "L colour");
            }
            nl++;
        }
    }
    fclose(f);
    free(bolt);
    check(nb == biomeCount && np > 1000 && nz > 100 && nr >= 280 && nl == 6, "the fixture was read");
}

/* the byte writer of the synthetic packets */
typedef struct { uint8_t b[1 << 16]; size_t n; } Buf;
static void tp_put8(Buf *o, int v) { o->b[o->n++] = (uint8_t)v; }
static void tp_put32(Buf *o, uint32_t v) { tp_put8(o, (int)(v >> 24)); tp_put8(o, (int)(v >> 16)); tp_put8(o, (int)(v >> 8)); tp_put8(o, (int)v); }
static void tp_put64(Buf *o, uint64_t v) { tp_put32(o, (uint32_t)(v >> 32)); tp_put32(o, (uint32_t)v); }
static void tp_putvar(Buf *o, uint32_t v)
{
    while (v >= 0x80U) { tp_put8(o, (int)(v & 0x7FU) | 0x80); v >>= 7; }
    tp_put8(o, (int)v);
}
static void tp_putstr(Buf *o, const char *s) { size_t l = strlen(s), i; tp_putvar(o, (uint32_t)l); for (i = 0; i < l; i++) tp_put8(o, s[i]); }

/* a biome container of 4 x 4 x 4 ids: one id (bits 0), or a palette of up to 8 ids (bits 1..3) or direct ids (bits 7) */
static void put_biomes(Buf *o, const int *ids, int bits, const int *pal, int npal)
{
    int i, per, words;
    uint64_t w[64] = {0};

    tp_put8(o, bits);
    if (bits == 0) { tp_putvar(o, (uint32_t)ids[0]); return; }
    if (bits <= 3) { tp_putvar(o, (uint32_t)npal); for (i = 0; i < npal; i++) tp_putvar(o, (uint32_t)pal[i]); }
    per = 64 / bits;
    words = (64 + per - 1) / per;
    for (i = 0; i < 64; i++) {
        int v = ids[i];

        if (bits <= 3) { int k; for (k = 0; k < npal; k++) if (pal[k] == ids[i]) v = k; }
        w[i / per] |= (uint64_t)v << ((i % per) * bits);
    }
    for (i = 0; i < words; i++) tp_put64(o, w[i]);
}

/* a level_chunk_with_light with every section air and the given biomes (24 sections; section 0 uses ids[]) */
static size_t chunk_packet(Buf *o, int cx, int cz, int bits, const int *ids0, int biomeAll, const int *pal, int npal)
{
    Buf data = {{0}, 0};
    int s, i, same[64];

    for (i = 0; i < 64; i++) same[i] = biomeAll;
    for (s = 0; s < 24; s++) {
        tp_put8(&data, 0); tp_put8(&data, 0); tp_put8(&data, 0); tp_put8(&data, 0);
        tp_put8(&data, 0); tp_putvar(&data, 0);                                  /* block states: single air */
        if (s == 0 && ids0 != NULL) put_biomes(&data, ids0, bits, pal, npal);
        else put_biomes(&data, same, 0, NULL, 0);
    }
    o->n = 0;
    tp_put32(o, (uint32_t)cx); tp_put32(o, (uint32_t)cz);
    tp_putvar(o, 1); tp_putvar(o, 4); tp_putvar(o, 2); tp_put64(o, 0x1111); tp_put64(o, 0x2222);     /* one heightmap of two longs */
    tp_putvar(o, (uint32_t)data.n);
    memcpy(o->b + o->n, data.b, data.n); o->n += data.n;
    tp_putvar(o, 0);
    return o->n;
}

static void test_packets(void)
{
    static WxWorld w;
    Buf p = {{0}, 0};
    int plains, snowy, desert, i, ids[64], pal[3];
    uint8_t entry_nbt[64];
    size_t k = 0;

    wx_world_init(&w);
    plains = wx_biome_index(&w.biomes, "plains");
    snowy = wx_biome_index(&w.biomes, "snowy_plains");
    desert = wx_biome_index(&w.biomes, "desert");
    check(plains >= 0 && snowy >= 0 && desert >= 0, "the biome table has plains, snowy_plains and desert");

    /* the registry: names in order, no data; a data pack biome carries its own climate */
    p.n = 0;
    tp_putstr(&p, "minecraft:worldgen/biome");
    tp_putvar(&p, 3);
    tp_putstr(&p, "minecraft:desert"); tp_put8(&p, 0);
    tp_putstr(&p, "minecraft:plains"); tp_put8(&p, 0);
    tp_putstr(&p, "mypack:icy");
    tp_put8(&p, 1);
    entry_nbt[k++] = 10;                                                     /* compound, no name */
    entry_nbt[k++] = 1; entry_nbt[k++] = 0; entry_nbt[k++] = 17; memcpy(entry_nbt + k, "has_precipitation", 17); k += 17; entry_nbt[k++] = 1;
    entry_nbt[k++] = 5; entry_nbt[k++] = 0; entry_nbt[k++] = 11; memcpy(entry_nbt + k, "temperature", 11); k += 11;
    entry_nbt[k++] = 0xBF; entry_nbt[k++] = 0x80; entry_nbt[k++] = 0; entry_nbt[k++] = 0;                        /* -1.0f */
    entry_nbt[k++] = 0;
    memcpy(p.b + p.n, entry_nbt, k); p.n += k;
    wx_on_registry(&w, p.b, p.n);
    check(w.biomes.n == 3 && strcmp(w.biomes.name[0], "desert") == 0 && strcmp(w.biomes.name[2], "mypack:icy") == 0, "registry names");
    check(w.biomes.plains == 1 && !w.biomes.clim[0].hasPrecip && w.biomes.clim[1].hasPrecip, "registry climate from the table");
    check(w.biomes.clim[2].hasPrecip && w.biomes.clim[2].temp == -1.0f && !w.biomes.clim[2].frozen, "registry climate from entry data");
    check(wx_climate_precip(&w.biomes.clim[2], 0, 64, 0, 63) == WX_SNOW && wx_climate_precip(&w.biomes.clim[1], 0, 64, 0, 63) == WX_RAIN &&
        wx_climate_precip(&w.biomes.clim[0], 0, 64, 0, 63) == WX_NONE, "snow, rain, none by the registry");
    wx_world_init(&w);

    /* a chunk with one biome everywhere but the first section (a palette of three, 2 bits) */
    for (i = 0; i < 64; i++) ids[i] = i % 3 == 0 ? snowy : (i % 3 == 1 ? desert : plains);
    pal[0] = desert; pal[1] = snowy; pal[2] = plains;
    chunk_packet(&p, 3, -2, 2, ids, plains, pal, 3);
    wx_on_packet(&w, WX_PKT_LEVEL_CHUNK, p.b, p.n);
    check(wx_col_find(&w.cols, 3, -2) != NULL, "the chunk is stored");
    for (i = 0; i < 64; i++) {
        int qx = 12 + (i & 3), qz = -8 + ((i >> 2) & 3), qy = -16 + (i >> 4);

        check(wx_noise_biome(&w, qx, qy, qz) == ids[i], "the biome of a quart cell of section 0");
    }
    check(wx_noise_biome(&w, 12, 40, -8) == plains, "the biome of a higher section");
    check(wx_noise_biome(&w, 12, -1000, -8) == ids[0] && wx_noise_biome(&w, 12, 1000, -8) == plains, "the biome y is clamped to the build height");
    check(wx_noise_biome(&w, 0, 0, 0) == -1, "an absent chunk has no biome");
    check(wx_precip_at(&w, 0, 64, 0) == WX_NONE, "no precipitation in an unloaded chunk");
    check(wx_precip_at(&w, 50, 64, -25) == WX_RAIN, "plains rain (the chunk is loaded)");

    /* direct biome ids (7 bits) */
    for (i = 0; i < 64; i++) ids[i] = (i * 5) % 67;
    chunk_packet(&p, 0, 0, 7, ids, plains, NULL, 0);
    wx_on_packet(&w, WX_PKT_LEVEL_CHUNK, p.b, p.n);
    for (i = 0; i < 64; i++) check(wx_noise_biome(&w, i & 3, -16 + (i >> 4), (i >> 2) & 3) == ids[i], "direct biome ids");

    /* chunk_biomes replaces the biomes of the sections */
    {
        Buf d = {{0}, 0};
        int s, one[64];

        for (i = 0; i < 64; i++) one[i] = desert;
        for (s = 0; s < 24; s++) put_biomes(&d, one, 0, NULL, 0);
        p.n = 0;
        tp_putvar(&p, 1);
        tp_put32(&p, (uint32_t)(int32_t)0); tp_put32(&p, (uint32_t)(int32_t)0);      /* ChunkPos long: z then x */
        tp_putvar(&p, (uint32_t)d.n);
        memcpy(p.b + p.n, d.b, d.n); p.n += d.n;
        wx_on_packet(&w, WX_PKT_BIOMES, p.b, p.n);
        check(wx_noise_biome(&w, 1, -16, 1) == desert && wx_noise_biome(&w, 1, 60, 1) == desert, "chunk_biomes");
    }
    /* forget_level_chunk: z then x */
    p.n = 0; tp_put32(&p, (uint32_t)(int32_t)-2); tp_put32(&p, 3);
    wx_on_packet(&w, WX_PKT_FORGET_CHUNK, p.b, p.n);
    check(wx_col_find(&w.cols, 3, -2) == NULL && wx_col_find(&w.cols, 0, 0) != NULL, "forget_level_chunk");
    for (i = 0; i < 300; i++) {                      /* the hash table grows and keeps its columns */
        chunk_packet(&p, i - 150, 7 * i - 20, 0, NULL, plains, NULL, 0);
        wx_on_packet(&w, WX_PKT_LEVEL_CHUNK, p.b, p.n);
    }
    for (i = 0; i < 300; i += 2) {
        p.n = 0; tp_put32(&p, (uint32_t)(7 * i - 20)); tp_put32(&p, (uint32_t)(i - 150));
        wx_on_packet(&w, WX_PKT_FORGET_CHUNK, p.b, p.n);
    }
    for (i = 0; i < 300; i++) check((wx_col_find(&w.cols, i - 150, 7 * i - 20) != NULL) == (i % 2 == 1), "hash table after removals");

    /* login: a new level with the zoom seed and the sea level */
    p.n = 0;
    tp_put32(&p, 7); tp_put8(&p, 0);
    tp_putvar(&p, 1); tp_putstr(&p, "minecraft:overworld");
    tp_putvar(&p, 20); tp_putvar(&p, 10); tp_putvar(&p, 10);
    tp_put8(&p, 0); tp_put8(&p, 1); tp_put8(&p, 0);
    tp_putvar(&p, 0); tp_putstr(&p, "minecraft:overworld"); tp_put64(&p, 0x1122334455667788ULL);
    tp_put8(&p, 0); tp_put8(&p, 0xFF); tp_put8(&p, 0); tp_put8(&p, 0);
    tp_put8(&p, 0);
    tp_putvar(&p, 0); tp_putvar(&p, 70);
    tp_put8(&p, 0);
    wx_on_packet(&w, SK_PKT_LOGIN, p.b, p.n);
    check(w.zoomSeed == 0x1122334455667788LL && w.seaLevel == 70 && w.cols.count == 0, "login: zoom seed, sea level, a new level");

    /* the lightning entity: add_entity (type 78) and remove_entities */
    p.n = 0;
    tp_putvar(&p, 99);
    for (i = 0; i < 16; i++) tp_put8(&p, i);
    tp_putvar(&p, WX_ET_LIGHTNING_BOLT);
    {
        double xyz[3] = {10.5, 64.0, -3.25};

        for (i = 0; i < 3; i++) { uint64_t u; memcpy(&u, &xyz[i], 8); tp_put64(&p, u); }
    }
    wx_on_packet(&w, WX_PKT_ADD_ENTITY, p.b, p.n);
    check(w.bolt[0].used && w.bolt[0].id == 99 && w.bolt[0].x == 10.5 && w.bolt[0].z == -3.25 && w.bolt[0].life == 2, "a lightning bolt entity");
    p.n = 0; tp_putvar(&p, 1); tp_putvar(&p, 99);
    wx_on_packet(&w, WX_PKT_REMOVE_ENTITIES, p.b, p.n);
    check(!w.bolt[0].used, "remove_entities");
}

static void test_lightning(void)
{
    static WxWorld w;
    int run, ticks, lastFlash, discard;

    for (run = 0; run < 40; run++) {
        int sawFlashes = 0, flashesAtStart, prevLife;

        wx_world_init(&w);
        wx_bolt_add(&w, 1000 + run, 5.0 * run, 70.0, -9.0);
        flashesAtStart = w.bolt[0].flashes;
        check(flashesAtStart >= 1 && flashesAtStart <= 3, "a bolt has 1 to 3 flashes");
        prevLife = 2;
        discard = -1;
        lastFlash = -1;
        for (ticks = 0; ticks < 200; ticks++) {
            int flashing;

            wx_tick(&w);
            flashing = w.skyFlash > 0;
            if (flashing) lastFlash = ticks;
            if (!w.bolt[0].used) { discard = ticks; break; }
            if (w.bolt[0].life == 1 && prevLife < 1) sawFlashes++;          /* a new flash restarts the life at 1 */
            check(w.bolt[0].life <= 1, "the life never exceeds 1 after a tick");
            prevLife = w.bolt[0].life;
        }
        check(discard > 0, "the bolt discards itself");
        check(sawFlashes == flashesAtStart - 1 || (flashesAtStart == 1 && sawFlashes == 0) || sawFlashes == flashesAtStart, "the flashes are counted down");
        check(lastFlash >= 1 && lastFlash < discard + 3, "the sky flash happens while the bolt lives");
        /* the sky flash falls to 0 within 2 ticks of the last life >= 0 tick */
        for (ticks = 0; ticks < 3; ticks++) wx_tick(&w);
        check(w.skyFlash == 0, "the sky flash ends");
    }
    /* the first ticks of a bolt: life 2 -> 1 flash, 1 -> 0 flash, 0 -> -1 no new flash; the flash time counts down in ClientLevel.tick first */
    wx_world_init(&w);
    wx_bolt_add(&w, 5, 0, 64, 0);
    w.bolt[0].flashes = 0;
    wx_tick(&w); check(w.skyFlash == 2 && w.bolt[0].life == 1, "tick 1: the flash is set to 2");
    wx_tick(&w); check(w.skyFlash == 2 && w.bolt[0].life == 0, "tick 2: counted down to 1 and set to 2 again");
    wx_tick(&w); check(w.skyFlash == 1 && !w.bolt[0].used, "tick 3: life below 0 with no flashes left discards the bolt, the flash time is 1");
    wx_tick(&w); check(w.skyFlash == 0, "tick 4: the sky is back");
    wx_world_reset(&w);
    check(w.skyFlash == 0, "a new level has no flash");
    {
        SkEnv e, base;

        sk_env_compute(0, 1000, 0.0f, 0.0f, 1, &base);
        e = base;
        wx_apply_flash(&e, 0);
        check(memcmp(&e, &base, sizeof(e)) == 0, "no flash, no change");
        wx_apply_flash(&e, 2);
        check_near(e.skyColor[0], base.skyColor[0] + (0.8f - base.skyColor[0]) * 0.22f, 1e-6, "flash sky r", 0);
        check_near(e.skyColor[2], base.skyColor[2] + (1.0f - base.skyColor[2]) * 0.22f, 1e-6, "flash sky b", 0);
        check(e.skyLightFactor == 1.0f, "flash sky light factor");
        sk_env_compute(0, 15000, 1.0f, 1.0f, 1, &base);
        check(base.skyLightFactor < 1.0f, "a thundering night is dark before the flash");
    }
}

static void test_columns(void)
{
    static WxWorld w;
    McError err;
    McWorld *world = mc_world_create(-64, 384, &err);
    Buf p = {{0}, 0};
    int x, z, plains, snowy, desert, rain = 0, snow = 0, none = 0, i, n, nRain;
    static WxVert verts[WX_DIAM * WX_DIAM * 4];

    check(world != NULL, "a MEDIUM world");
    if (world == NULL) return;
    wx_world_init(&w);
    plains = wx_biome_index(&w.biomes, "plains");
    snowy = wx_biome_index(&w.biomes, "snowy_plains");
    desert = wx_biome_index(&w.biomes, "desert");
    /* chunks (-2..1)^2: plains, with the chunk (0,0) snowy and (1,0) desert */
    for (z = -2; z <= 1; z++) {
        for (x = -2; x <= 1; x++) {
            chunk_packet(&p, x, z, 0, NULL, x == 0 && z == 0 ? snowy : (x == 1 && z == 0 ? desert : plains), NULL, 0);
            wx_on_packet(&w, WX_PKT_LEVEL_CHUNK, p.b, p.n);
        }
    }
    /* a stone floor at y = 62 and a roof at y = 80 over x 2..3 of the plains chunk (-1, 0)... */
    for (z = -30; z <= 30; z++) for (x = -30; x <= 30; x++) check(mc_world_set_block(world, x, 62, z, 1, &err), "set floor");
    for (z = -8; z <= -5; z++) for (x = -8; x <= -5; x++) check(mc_world_set_block(world, x, 80, z, 1, &err), "set roof");
    (void)mc_world_light_update(world, &err);
    check(mc_world_motion_blocking_height(world, 0, 0) == 63, "height over the floor");
    check(mc_world_motion_blocking_height(world, -6, -6) == 81, "height under the roof");
    check(mc_world_motion_blocking_height(world, 100, 100) == -64, "height of an empty column");
    mc_world_set_block(world, 0, 40, 0, 1, &err);
    mc_world_set_block(world, 1, 70, 1, 1, &err);
    check(mc_world_motion_blocking_height(world, 1, 1) == 71 && mc_world_motion_blocking_height(world, 0, 0) == 63, "the highest block wins");

    wx_scan(&w, world, 0, 64, 0);
    for (i = 0; i < WX_DIAM * WX_DIAM; i++) {
        if (w.cache.cell[i].kind == WX_RAIN) rain++;
        else if (w.cache.cell[i].kind == WX_SNOW) snow++;
        else none++;
    }
    /* the column (0,0) has the biome snowy_plains and is cold, the chunk (1, 0) is desert: x 16.. is not within 10 of x = 0 */
    check(snow > 0 && rain > 0 && snow + rain + none == WX_DIAM * WX_DIAM, "rain and snow columns around the camera");
    for (i = 0; i < WX_DIAM * WX_DIAM; i++) {
        const WxCell *c = &w.cache.cell[i];

        if (c->kind == WX_NONE) continue;
        check(c->topY - c->bottomY > 0 && c->bottomY >= 63 && c->topY >= 74 - 0 && c->sky == 15, "column extent and light");
        check(c->kind == (wx_precip_at(&w, c->x, 64, c->z)), "column kind is the precipitation at the camera height");
        check(c->x != -6 || c->z != -6, "no column under the roof");
    }
    n = wx_build_columns(&w, 1234, 0.5f, 0.5, 64.5, 0.5, 1.0f, verts, WX_DIAM * WX_DIAM * 4, &nRain);
    check(n == (rain + snow) * 4 && nRain == rain * 4, "the quads: rain first, then snow");
    for (i = 0; i < n; i++) check(verts[i].c[3] >= 0.5f * 0.99f - 0.01f && verts[i].c[3] <= 1.0f, "alpha between the near and far values");
    /* the cache is reused until the tick changes */
    wx_scan(&w, world, 0, 64, 0);
    check(w.cache.valid, "the cache is valid");
    wx_tick(&w);
    wx_scan(&w, world, 0, 64, 0);
    check(w.cache.stamp == w.stamp, "the cache follows the tick");
    mc_world_destroy(world);
}

int main(void)
{
    test_fixture();
    test_packets();
    test_lightning();
    test_columns();
    if (failures != 0) {
        fprintf(stderr, "%d high weather checks failed\n", failures);
        return 1;
    }
    puts("high weather tests passed");
    return 0;
}

#endif
