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

int main(void)
{
    test_fixture();
    if (failures == 0) puts("high sky tests passed");
    return failures == 0 ? 0 : 1;
}

#endif
