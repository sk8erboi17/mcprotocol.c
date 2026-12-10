/* HIGH damage feedback tests: GameRenderer.bobHurt and the death fov against tests/fixtures/feedback/bob.txt
 * (tools/feedback_oracle runs Mojang's PoseStack/Axis/Mth), then the numeric parts that follow. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high feedback (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high feedback: %s\n", what);
        failures++;
    }
}

static void check_near(float got, float want, float tol, const char *what, int row)
{
    if (!(fabsf(got - want) <= tol)) {
        fprintf(stderr, "FAIL high feedback: %s at row %d: got %.9g want %.9g\n", what, row, (double)got, (double)want);
        failures++;
    }
}

static void test_bob_fixture(void)
{
    FILE *f = fopen("tests/fixtures/feedback/bob.txt", "r");
    char line[1024];
    int rows = 0;

    if (f == NULL) { fprintf(stderr, "FAIL high feedback: no bob fixture\n"); failures++; return; }
    while (fgets(line, sizeof(line), f) != NULL) {
        double v[20];
        int n = 0, i;
        char *p, *end;
        float m[9];

        if (line[0] == '#') continue;
        for (p = line; n < 20; ) {
            while (*p == ' ' || *p == '|') p++;
            v[n] = strtod(p, &end);
            if (end == p) break;
            n++; p = end;
        }
        if (n < 16) continue;
        fx_bob_hurt((int)v[0], (int)v[1], (float)v[2], (int)v[3], (int)v[4], (float)v[5], m);
        for (i = 0; i < 9; i++) check_near(m[i], (float)v[6 + i], 2e-5f, "bobHurt matrix", rows);
        check_near((int)v[3] ? fx_death_fov_div((int)v[4], (float)v[5]) : 1.0f, (float)v[15], 1e-6f, "death fov divisor", rows);
        rows++;
    }
    fclose(f);
    check(rows == 1100, "bob fixture rows");
}

int main(void)
{
    test_bob_fixture();
    if (failures != 0) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("high feedback tests passed");
    return 0;
}

#endif
