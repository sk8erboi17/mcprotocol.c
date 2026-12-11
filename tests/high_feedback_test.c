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

/* OverlayTexture: the hurt pixel is 0xB2FF0000 (alpha 178), the white rows have alpha (1 - u / 15 * 0.75) * 255 */
static void test_overlay(void)
{
    int u;

    check(fx_overlay_alpha(1, 0.0f) == 178 && fx_overlay_alpha(1, 0.9f) == 178, "the red overlay wins over the white one");
    check(fx_overlay_alpha(0, 0.0f) == 255, "no overlay is alpha 255");
    for (u = 1; u <= 15; u++) {
        int want = (int)((1.0f - (float)u / 15.0f * 0.75f) * 255.0f), got = fx_overlay_alpha(0, (float)u / 15.0f + 0.001f);

        check((got & 1) == 1 && (got == want || got == (want | 1)), "white overlay alpha by u");
    }
    check(fx_overlay_alpha(0, 1.0f) == 63, "full white flash alpha is 63 (0.25 * 255)");
    /* CreeperRenderer.getWhiteOverlayProgress: flashes on the odd tenths, clamped to 0.5..1 */
    check(fx_creeper_flash(0.05f) == 0.0f && fx_creeper_flash(0.15f) == 0.5f && fx_creeper_flash(0.35f) == 0.5f, "creeper flash steps");
    check(fx_creeper_flash(0.75f) == 0.75f && fx_creeper_flash(0.85f) == 0.0f && fx_creeper_flash(1.0f) == 0.0f, "creeper flash 0.75");
}

/* FlameFeatureRenderer.prepare: a layer per 0.45 blocks of height / (width * 1.4), narrowing by 0.9, 0.03 deeper */
static void test_flame(void)
{
    EmSprite f0 = {"a", 0.0f, 0.0f, 0.1f, 0.1f}, f1 = {"b", 0.2f, 0.2f, 0.3f, 0.3f};
    double q[16][4][5], pos[3] = {10.0, 64.0, -5.0};
    int n = fx_flame_quads(0.6f, 1.95f, 0.0f, pos, &f0, &f1, q, 16);
    float s = 0.6f * 1.4f;

    check(n == 6, "a zombie sized flame has 6 layers (1.95 / 0.84 = 2.32, minus 0.45 until it is not positive)");
    check(fx_flame_quads(0.6f, 0.4f, 0.0f, pos, &f0, &f1, q, 16) == 2, "a 0.4 high entity has two layers (0.476 then 0.026)");
    n = fx_flame_quads(0.6f, 1.95f, 0.0f, pos, &f0, &f1, q, 16);
    /* camera yaw 0: the quads face +z... Ry(PI) turns local +z to world -z (toward a camera looking along +z), x flips */
    check_near((float)q[0][0][0], (float)(10.0 + (double)s * 0.5), 1e-5f, "layer 0 corner 0 x", 0);
    check_near((float)q[0][1][0], (float)(10.0 - (double)s * 0.5), 1e-5f, "layer 0 corner 1 x", 0);
    check_near((float)q[0][0][1], 64.0f, 1e-5f, "layer 0 bottom", 0);
    check_near((float)q[0][2][1], (float)(64.0 + (double)s * 1.4), 1e-5f, "layer 0 top", 0);
    check_near((float)q[0][0][2], (float)(-5.0 - (double)s * (double)(0.3f - 2 * 0.02f)), 1e-5f, "layer 0 z toward the camera", 0);
    check_near((float)q[1][0][1], (float)(64.0 + (double)s * 0.45), 1e-5f, "layer 1 is 0.45 higher", 0);
    check_near((float)q[1][1][0], (float)(10.0 - (double)s * 0.45), 1e-5f, "layer 1 half width is 0.45", 0);
    check_near((float)q[1][0][2], (float)(-5.0 - (double)s * (double)(0.3f - 2 * 0.02f - 0.03f)), 1e-5f, "layer 1 is 0.03 further", 0);
    check(q[0][0][3] == (double)f0.u1 || q[0][0][3] == (double)f0.u0, "layer 0 uses fire_0");
    check(q[1][0][3] == (double)f1.u1 || q[1][0][3] == (double)f1.u0, "layer 1 uses fire_1");
    check(q[0][0][3] == (double)f0.u0 && q[2][0][3] == (double)f0.u1, "the u is swapped on layers 0 and 1, not on 2 and 3");
}

static void test_fire_flags(void)
{
    unsigned char pk[16];

    fx_on_packet(50, pk, 0);
    check(fx_flags(7) == 0, "unknown entity has no flags");
    /* A server can send the optional custom name before the shared flags. */
    const uint8_t data[] = {7, 2,6,1,8,0,1,'X', 0,0,1, 0xff};
    McEntityMetadataIterator it;
    McEntityMetadataEntry e;
    int32_t id;
    check(high_metadata(data, sizeof(data), &id, &it), "mixed metadata packet decodes");
    while (mc_entity_metadata_iterator_next(&it, &e)) fx_metadata(id, &e);
    check(fx_flags(7) == 1 && fx_displays_fire(7, 154), "on fire flag of a zombie");
    check(!fx_displays_fire(7, 14) && !fx_displays_fire(7, 58) && !fx_displays_fire(7, 150), "blaze, ghast and wither skeleton are fire immune");
    pk[0] = 1; pk[1] = 7;
    fx_on_packet(78, pk, 2);
    check(fx_flags(7) == 0, "removal drops the flags");
}

int main(void)
{
    test_bob_fixture();
    test_flame();
    test_fire_flags();
    test_overlay();
    if (failures != 0) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("high feedback tests passed");
    return 0;
}

#endif
