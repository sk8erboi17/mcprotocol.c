/* HIGH projectile tests: the PROJECTILES region of render.m. The orientation of the arrow and trident transforms
 * (the model's +x tip along the velocity, ArrowRenderer: YP yRot - 90, ZP xRot), the client tick physics
 * (position += delta, delta *= 0.99, delta.y -= 0.05 for an arrow: the numbers of Projectile / AbstractArrow.tick),
 * the rotation smoothing, the collision stop and the fading correction. Pure C. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>
#include <stdlib.h>

#if !MC_MEDIUM_AVAILABLE
int main(void) { puts("SKIP high projectile (MEDIUM unavailable on this target)"); return 0; }
#else

static int failures, checks;

static void near(double a, double b, double eps, const char *what)
{
    checks++;
    if (fabs(a - b) > eps) { fprintf(stderr, "FAIL high projectile: %s: %.9g, expected %.9g\n", what, a, b); failures++; }
}

static int solid_floor(void *ctx, int x, int y, int z) { (void)ctx; (void)x; (void)z; return y < 0; }

int main(void)
{
    const PjDesc *arrow = pj_describe(PJT_ARROW), *snow = pj_describe(PJT_SNOWBALL), *fb = pj_describe(PJT_FIREBALL);
    const PjDesc *trident = pj_describe(PJT_TRIDENT);
    PjMeta meta;
    PjTrack t;
    double p0[3] = {10.0, 70.0, -4.0}, v0[3] = {0.0, 0.4, 0.5}, nv[3] = {0, 0, 0};
    int i;

    memset(&meta, 0, sizeof(meta));
    meta.color = -1;
    if (arrow == NULL || snow == NULL || fb == NULL || trident == NULL || pj_describe(PJT_FIREWORK_ROCKET) == NULL ||
            pj_describe(PJT_WIND_CHARGE) == NULL || pj_describe(PJT_EGG) == NULL || pj_describe(PJT_ENDER_PEARL) == NULL) {
        fputs("FAIL high projectile: type table\n", stderr);
        return 1;
    }
    /* the arrow model's tip (+x) goes along the velocity for every direction */
    for (i = 0; i < 12; i++) {
        double vx = cos((double)i * 0.9) * 0.7, vy = sin((double)i * 1.3) * 0.5, vz = sin((double)i * 0.9) * 0.7 + 0.1;
        double h = sqrt(vx * vx + vz * vz), len = sqrt(vx * vx + vy * vy + vz * vz);
        float yRot = (float)(atan2(vx, vz) * 180.0 / 3.14159265358979323846), xRot = (float)(atan2(vy, h) * 180.0 / 3.14159265358979323846);
        EmMat m;
        double pos[3] = {0, 0, 0};

        pj_model_frame(&m, PJK_ARROW, pos, yRot, xRot);
        near(m.m[0], vx / len, 1e-5, "arrow tip x");
        near(m.m[4], vy / len, 1e-5, "arrow tip y");
        near(m.m[8], vz / len, 1e-5, "arrow tip z");
        /* the trident's pole (+y of the model, the spikes at -y) points along the velocity, the spikes forward */
        pj_model_frame(&m, PJK_TRIDENT, pos, yRot, xRot);
        near(-m.m[1], vx / len, 1e-5, "trident forward x");
        near(-m.m[5], vy / len, 1e-5, "trident forward y");
        near(-m.m[9], vz / len, 1e-5, "trident forward z");
    }
    /* AbstractArrow tick: v (0, 0.4, 0.5) -> (0, 0.4 * 0.99 - 0.05, 0.495) after one tick, the position moved by the old delta */
    memset(&t, 0, sizeof(t));
    pj_tick(&t, arrow, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    pj_tick(&t, arrow, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    near(t.pos[1], 70.4, 1e-12, "arrow y after one tick");
    near(t.pos[2], -3.5, 1e-12, "arrow z after one tick");
    near(t.vel[1], 0.346, 1e-12, "arrow vy after one tick");
    near(t.vel[2], 0.495, 1e-12, "arrow vz after one tick");
    near((double)t.xRot, 0.2 * atan2(0.346, 0.495) * 180.0 / 3.14159265358979323846, 1e-3, "arrow pitch smoothing");
    pj_tick(&t, arrow, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    near(t.pos[1], 70.4 + 0.346, 1e-12, "arrow y after two ticks");
    near(t.vel[1], 0.346 * 0.99 - 0.05, 1e-12, "arrow vy after two ticks");
    /* a snowball: gravity 0.03 */
    memset(&t, 0, sizeof(t));
    pj_tick(&t, snow, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    pj_tick(&t, snow, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    near(t.vel[1], 0.4 * 0.99 - 0.03, 1e-12, "snowball vy");
    /* a fireball keeps its delta and flies straight */
    memset(&t, 0, sizeof(t));
    pj_tick(&t, fb, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    for (i = 0; i < 5; i++) pj_tick(&t, fb, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    near(t.pos[1], 70.0 + 5 * 0.4, 1e-9, "fireball y");
    /* NoGravity and the arrow in the ground */
    memset(&t, 0, sizeof(t));
    meta.noGravity = 1;
    pj_tick(&t, arrow, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    pj_tick(&t, arrow, p0, v0, 0.0f, 0.0f, &meta, NULL, NULL);
    near(t.vel[1], 0.4 * 0.99, 1e-12, "no gravity vy");
    meta.noGravity = 0;
    meta.inGround = 1;
    pj_tick(&t, arrow, p0, v0, 33.0f, -12.0f, &meta, NULL, NULL);
    near(t.pos[1], 70.4, 1e-12, "arrow in the ground stays");
    near((double)t.yRot, 33.0, 1e-6, "arrow in the ground takes the world's rotation");
    meta.inGround = 0;
    /* the floor stops it at the surface (y = 0), and a server position unsticks it with a fading offset */
    memset(&t, 0, sizeof(t));
    {
        double q0[3] = {0.5, 1.0, 0.5}, qv[3] = {0.0, -0.6, 0.3}, q1[3];

        pj_tick(&t, arrow, q0, qv, 0.0f, 0.0f, &meta, solid_floor, NULL);
        pj_tick(&t, arrow, q0, qv, 0.0f, 0.0f, &meta, solid_floor, NULL);
        pj_tick(&t, arrow, q0, qv, 0.0f, 0.0f, &meta, solid_floor, NULL);
        near(t.stuck, 1, 0, "arrow hits the floor");
        near(t.pos[1] > -0.01 && t.pos[1] < 0.0 ? 1 : 0, 1, 0, "arrow ends just inside the floor");
        pj_tick(&t, arrow, q0, qv, 0.0f, 0.0f, &meta, solid_floor, NULL);
        near(t.pos[1] > -0.01 && t.pos[1] < 0.0 ? 1 : 0, 1, 0, "a stuck arrow does not move");
        q1[0] = 0.5; q1[1] = 0.2; q1[2] = 0.9;
        pj_tick(&t, arrow, q1, qv, 0.0f, 0.0f, &meta, solid_floor, NULL);
        near(t.stuck, 0, 0, "the world's position unsticks");
        near(t.pos[1], 0.2, 1e-12, "the world's position is taken");
        near(fabs(t.off[1]) > 0.0 ? 1 : 0, 1, 0, "the correction leaves an offset");
        for (i = 0; i < 12; i++) pj_tick(&t, arrow, q1, qv, 0.0f, 0.0f, &meta, solid_floor, NULL);
        near(t.off[1], 0.0, 1e-3, "the offset fades");
    }
    (void)nv;
    if (failures != 0) { fprintf(stderr, "FAIL high projectile: %d failures\n", failures); return 1; }
    printf("PASS high projectile (%d checks)\n", checks);
    return 0;
}

#endif
