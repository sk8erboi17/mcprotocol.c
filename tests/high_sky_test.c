/* HIGH sky tests: the environment attributes of the overworld (sun/moon/star angle, moon phase, star
 * brightness, sky/fog/cloud/sunrise colours, sky light) against tests/fixtures/sky/sky.txt
 * (tools/sky_oracle runs Mojang's 26.3 timelines, attribute layers and weather layers), plus the
 * clocks, the packets, the lightmap and the geometry builders. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high sky (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high sky: %s\n", what);
        failures++;
    }
}

static void check_near(float got, float want, float tol, const char *what, long t)
{
    if (!(fabsf(got - want) <= tol)) {
        fprintf(stderr, "FAIL high sky: %s at t=%ld: got %.9g want %.9g\n", what, t, (double)got, (double)want);
        failures++;
    }
}

static void test_fixture(void)
{
    FILE *f = fopen("tests/fixtures/sky/sky.txt", "r");
    char line[2048];
    int rows = 0;

    if (f == NULL) { fprintf(stderr, "FAIL high sky: no fixture\n"); failures++; return; }
    while (fgets(line, sizeof(line), f) != NULL) {
        double v[40];
        int n = 0;
        char *p = line, *end;
        SkEnv e;
        long t;
        float rain, thunder;
        const float tol = 2e-5f;

        if (line[0] == '#') continue;
        while (n < 40 && (v[n] = strtod(p, &end), end != p)) { n++; p = end; }
        if (n < 31) continue;
        t = (long)v[0]; rain = (float)v[1]; thunder = (float)v[2];
        sk_env_compute(0, t, rain, thunder, 1, &e);
        check_near(e.sunAngle, (float)v[3], 1e-3f, "sunAngle", t);
        check_near(e.moonAngle, (float)v[4], 1e-3f, "moonAngle", t);
        check_near(e.starAngle, (float)v[5], 1e-3f, "starAngle", t);
        check_near((float)e.moonPhase, (float)v[6], 0.0f, "moonPhase", t);
        check_near(e.starBrightness, (float)v[7], tol, "starBrightness", t);
        check_near(e.skyColor[0], (float)v[8], tol, "sky r", t);
        check_near(e.skyColor[1], (float)v[9], tol, "sky g", t);
        check_near(e.skyColor[2], (float)v[10], tol, "sky b", t);
        check_near(e.fogColor[0], (float)v[11], tol, "fog r", t);
        check_near(e.fogColor[1], (float)v[12], tol, "fog g", t);
        check_near(e.fogColor[2], (float)v[13], tol, "fog b", t);
        check_near(e.cloudColor[0], (float)v[14], tol, "cloud r", t);
        check_near(e.cloudColor[1], (float)v[15], tol, "cloud g", t);
        check_near(e.cloudColor[2], (float)v[16], tol, "cloud b", t);
        check_near(e.cloudColor[3], (float)v[17], tol, "cloud a", t);
        check_near(e.sunrise[0], (float)v[18], tol, "sunrise r", t);
        check_near(e.sunrise[1], (float)v[19], tol, "sunrise g", t);
        check_near(e.sunrise[2], (float)v[20], tol, "sunrise b", t);
        check_near(e.sunrise[3], (float)v[21], tol, "sunrise a", t);
        check_near(e.skyLightColor[0], (float)v[22], tol, "skyLight r", t);
        check_near(e.skyLightColor[1], (float)v[23], tol, "skyLight g", t);
        check_near(e.skyLightColor[2], (float)v[24], tol, "skyLight b", t);
        check_near(e.skyLightFactor, (float)v[25], tol, "skyLightFactor", t);
        check_near(e.skyLightLevel, (float)v[26], 1e-4f, "skyLightLevel", t);
        check_near(e.ambient[0], (float)v[27], tol, "ambient", t);
        check_near(e.cloudHeight, (float)v[30], tol, "cloudHeight", t);
        rows++;
    }
    fclose(f);
    check(rows > 200, "fixture rows");
}


static void put_u64(uint8_t *p, uint64_t v)
{
    int i;

    for (i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (56 - 8 * i));
}

/* update_time, ClientClockManager and the client tick: the clock advances with the game time */
static void test_clock_and_packets(void)
{
    SkWorld w;
    uint8_t pk[64];
    size_t n = 0;
    float one = 1.0f, half = 0.5f;
    uint32_t u;

    sk_world_init(&w);
    put_u64(pk, 1000); n = 8;
    pk[n++] = 1;                      /* one clock */
    pk[n++] = 0;                      /* the overworld clock */
    pk[n++] = (uint8_t)(6000 & 0x7F) | 0x80; pk[n++] = (uint8_t)(6000 >> 7);   /* varlong 6000 */
    memset(pk + n, 0, 4); n += 4;     /* partial 0 */
    memcpy(&u, &one, 4);
    pk[n++] = (uint8_t)(u >> 24); pk[n++] = (uint8_t)(u >> 16); pk[n++] = (uint8_t)(u >> 8); pk[n++] = (uint8_t)u;
    sk_on_packet(&w, SK_PKT_UPDATE_TIME, pk, n);
    check(w.gotTime && w.gameTime == 1000 && w.clock[0].total == 6000, "update_time sets the clock");
    sk_world_tick(&w); sk_world_tick(&w); sk_world_tick(&w);
    check(w.clock[0].total == 6003 && w.gameTime == 1003, "three client ticks advance the clock by three");
    /* a clock at half rate: two ticks make one */
    w.clock[0].rate = half; w.clock[0].partial = 0.0f; w.clock[0].total = 100;
    sk_world_tick(&w); sk_world_tick(&w);
    check(w.clock[0].total == 101, "rate 0.5 advances every second tick");
    /* game events: rain level, thunder level, start and stop raining */
    {
        uint8_t ev[5] = {7, 0x3F, 0x00, 0x00, 0x00};   /* RAIN_LEVEL_CHANGE 0.5 */
        uint8_t th[5] = {8, 0x3F, 0x80, 0x00, 0x00};   /* THUNDER_LEVEL_CHANGE 1.0 */

        sk_on_packet(&w, SK_PKT_GAME_EVENT, ev, 5);
        check(fabsf(sk_rain_level(&w) - 0.5f) < 1e-6f, "rain level 0.5");
        sk_on_packet(&w, SK_PKT_GAME_EVENT, th, 5);
        check(fabsf(sk_thunder_level(&w) - 0.5f) < 1e-6f, "thunder level is thunder * rain");
    }
}

static void test_lightmap(void)
{
    SkEnv e;
    SkLightIn in;
    uint8_t lm[1024];

    sk_env_compute(0, 6000, 0.0f, 0.0f, 1, &e);
    sk_light_in(&e, 0.0f, &in);
    sk_lightmap_build(&in, lm);
    check(lm[(15 * 16 + 0) * 4] == 255 && lm[(15 * 16 + 0) * 4 + 2] == 255, "noon: sky 15 is white");
    check(lm[0] == 24, "noon: light 0 is the ambient colour with the gamma curve (24)");
    sk_env_compute(0, 18000, 0.0f, 0.0f, 1, &e);
    sk_light_in(&e, 0.0f, &in);
    sk_lightmap_build(&in, lm);
    check(lm[(15 * 16) * 4] < 120 && lm[(15 * 16) * 4 + 2] > lm[(15 * 16) * 4], "midnight: sky 15 is dark and blue");
    check(lm[(0 * 16 + 15) * 4] > 200, "midnight: block light 15 stays bright");
}

static void test_meshes(void)
{
    static SkVert stars[SK_STAR_VERTS];
    int n = sk_build_stars(stars), i, bad = 0;
    SkVert disc[24];
    uint8_t cells[4] = {1, 0, 0, 1};
    SkCloudTex tex = {cells, 2, 2};
    SkCloudVert cv[64];
    size_t nq;

    check(n > 6 * 600 && n % 6 == 0 && n <= SK_STAR_VERTS, "star count");
    for (i = 0; i < n; i++) {
        float d = sqrtf(stars[i].p[0] * stars[i].p[0] + stars[i].p[1] * stars[i].p[1] + stars[i].p[2] * stars[i].p[2]);

        if (fabsf(d - 100.0f) > 0.6f) bad++;
    }
    check(bad == 0, "stars lie on the sphere of radius 100");
    check(sk_build_disc(disc, 16.0f) == 24, "sky disc has 8 triangles");
    nq = sk_cloud_mesh(&tex, SK_CLOUD_BELOW, 0, 0, 0, 1, cv, 16);
    check(nq == 1, "flat clouds: one face for the one solid cell within radius 1");
}

int main(void)
{
    test_fixture();
    test_clock_and_packets();
    test_lightmap();
    test_meshes();
    if (failures == 0) puts("high sky tests passed");
    return failures == 0 ? 0 : 1;
}

#endif
