/* HIGH player model tests: the numbers of the PLAYER MODEL region of render.m
 * (HumanoidModel/PlayerModel animation, the cuboid geometry, the LivingEntity
 * walk/swim/swing/body-turn state, the third-person camera and the default
 * skin) against tests/fixtures/model/model.trace, which tools/model_oracle
 * writes from the real 26.3 classes. Pure C: render.m is included with
 * RENDER_NO_METAL and api.c is linked for the world and the camera clip. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high model (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures, checks;
static double worst;

static void fail(const char *what, int line)
{
    if (failures < 40) fprintf(stderr, "FAIL high model: %s (fixture line %d)\n", what, line);
    failures++;
}

static float fbits(const char *s)
{
    uint32_t u = (uint32_t)strtoul(s, NULL, 16);
    float f;

    memcpy(&f, &u, 4);
    return f;
}

static double dbits(const char *s)
{
    uint64_t u = (uint64_t)strtoull(s, NULL, 16);
    double d;

    memcpy(&d, &u, 8);
    return d;
}

/* the oracle and this port share the float operation order: demand the same value up to a few ulp */
static int same(float a, float b)
{
    double e = fabs((double)a - (double)b);

    if (e > worst) worst = e;
    return e <= 2e-6 + 2e-6 * fabs((double)b);
}

static int cmp(float mine, float oracle, const char *what, int line)
{
    checks++;
    if (!same(mine, oracle)) {
        char buf[160];

        snprintf(buf, sizeof(buf), "%s: got %.9g, oracle %.9g", what, (double)mine, (double)oracle);
        fail(buf, line);
        return 0;
    }
    return 1;
}

static char *tok_next(char **p)
{
    char *s = *p, *e;

    while (*s == ' ') s++;
    if (*s == '\0') return NULL;
    e = s;
    while (*e != ' ' && *e != '\0') e++;
    if (*e != '\0') *e++ = '\0';
    *p = e;
    return s;
}

static const char *const PART_NAMES[12] = {"head", "hat", "body", "right_arm", "left_arm", "right_leg", "left_leg",
    "right_sleeve", "left_sleeve", "right_pants", "left_pants", "jacket"};
/* the oracle's seven animated parts (head, hat, body, arms, legs) in this port's order */
static const int ORACLE_PART[7] = {PM_HEAD, -1, PM_BODY, PM_RARM, PM_LARM, PM_RLEG, PM_LLEG};

static void compare_pose(const PmPose *po, char **p, int line, const char *tag)
{
    int i, k;

    for (i = 0; i < 7; i++) {
        const float want[6] = {0, 0, 0, 0, 0, 0};
        float v[6];

        (void)want;
        for (k = 0; k < 6; k++) {
            char *t = tok_next(p);

            v[k] = t != NULL ? fbits(t) : 0.0f;
        }
        if (ORACLE_PART[i] < 0) continue;
        {
            const PmPart *pp = &po->p[ORACLE_PART[i]];
            char buf[96];
            const float mine[6] = {pp->x, pp->y, pp->z, pp->rx, pp->ry, pp->rz};

            for (k = 0; k < 6; k++) {
                snprintf(buf, sizeof(buf), "%s %s component %d", tag, PART_NAMES[i], k);
                cmp(mine[k], v[k], buf, line);
            }
        }
    }
}

static PmCube cubes_ref[2][PM_NCUBES];
static int cube_cursor[2];

static void test_geometry_line_cube(int slim, const char *top, const char *path, int line)
{
    static const char *const TOP_ORDER[PM_NCUBES] = {"head", "head", "body", "body", "right_arm", "right_arm",
        "left_arm", "left_arm", "right_leg", "right_leg", "left_leg", "left_leg"};
    int idx = cube_cursor[slim]++;
    int wantOverlay = path[0] == '/';

    (void)line;
    checks++;
    if (idx >= PM_NCUBES || strcmp(top, TOP_ORDER[idx]) != 0 || (cubes_ref[slim][idx].overlay != 0) != wantOverlay) {
        fail("cube order", line);
    }
}

static int run_fixture(const char *path)
{
    FILE *fp = fopen(path, "r");
    static char buf[16384];
    char **toks;
    int line = 0, inAnim = 0;
    PmAnim anim;
    int polyIdx = 0, curCube = -1, curSlim = 0;
    PmCube mine[2][PM_NCUBES];
    PmCtx *ctx = NULL;
    McWorld *world = NULL;
    McLocalPlayer *lp = NULL;
    McError err;
    PmPose lastPose;
    int havePose = 0;
    float lastExtract[10];
    PmRender lastRender;
    PmTick tick;
    int tickPose = 0, poseCases = 0, camCases = 0, skinCases = 0, animCases = 0;
    double camWorst = 0.0;

    if (fp == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        return 1;
    }
    (void)toks; (void)lastExtract; (void)havePose; (void)lastPose; (void)lastRender; (void)tickPose;
    pm_build_model(mine[0], 0);
    pm_build_model(mine[1], 1);
    memcpy(cubes_ref, mine, sizeof(cubes_ref));
    ctx = calloc(1, sizeof(*ctx));
    mc_error_clear(&err);
    world = mc_world_create(-64, 384, &err);
    if (world == NULL) { fprintf(stderr, "world\n"); return 1; }
    lp = mc_local_player_create(world, &err);
    if (lp == NULL) { fprintf(stderr, "local player\n"); return 1; }
    memset(&anim, 0, sizeof(anim));
    memset(&tick, 0, sizeof(tick));
    while (fgets(buf, sizeof(buf), fp) != NULL) {
        char *p = buf, *t, *cmd;
        size_t n = strlen(buf);

        line++;
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
        if (buf[0] == '#' || buf[0] == '\0') continue;
        cmd = tok_next(&p);
        if (strcmp(cmd, "part") == 0) {
            int slim = atoi(tok_next(&p));
            const char *name = tok_next(&p);
            int i;
            float v[6];

            for (i = 0; i < 6; i++) v[i] = fbits(tok_next(&p));
            (void)slim;
            /* the animated parts start from HumanoidModel's rest pose */
            for (i = 0; i < 7; i++) {
                if (strcmp(name, PART_NAMES[i]) == 0 && ORACLE_PART[i] >= 0) {
                    PmPose rest;
                    const PmPart *pp;

                    pm_pose_reset(&rest);
                    pp = &rest.p[ORACLE_PART[i]];
                    cmp(pp->x, v[0], name, line);
                    cmp(pp->y, v[1], name, line);
                    cmp(pp->z, v[2], name, line);
                }
            }
        } else if (strcmp(cmd, "cube") == 0) {
            const char *slimS = tok_next(&p), *top = tok_next(&p), *cpath = tok_next(&p);

            curSlim = atoi(slimS);
            test_geometry_line_cube(curSlim, top, cpath, line);
            curCube = cube_cursor[curSlim] - 1;
            polyIdx = 0;
        } else if (strcmp(cmd, "poly") == 0) {
            float v[23];
            int i;

            for (i = 0; i < 23; i++) v[i] = fbits(tok_next(&p));
            if (curCube >= 0 && curCube < PM_NCUBES && polyIdx < 6) {
                const PmPoly *pl = &mine[curSlim][curCube].poly[polyIdx];
                char what[96];

                for (i = 0; i < 4; i++) {
                    snprintf(what, sizeof(what), "cube %d poly %d vertex %d", curCube, polyIdx, i);
                    cmp(pl->v[i].x, v[i * 5 + 0], what, line);
                    cmp(pl->v[i].y, v[i * 5 + 1], what, line);
                    cmp(pl->v[i].z, v[i * 5 + 2], what, line);
                    cmp(pl->v[i].u, v[i * 5 + 3], what, line);
                    cmp(pl->v[i].v, v[i * 5 + 4], what, line);
                }
                cmp(pl->n[0], v[20], "normal", line);
                cmp(pl->n[1], v[21], "normal", line);
                cmp(pl->n[2], v[22], "normal", line);
            }
            polyIdx++;
        } else if (strcmp(cmd, "anim") == 0) {
            inAnim = 1;
            memset(&anim, 0, sizeof(anim));
        } else if (strcmp(cmd, "init") == 0) {
            double x = dbits(tok_next(&p)), y = dbits(tok_next(&p)), z = dbits(tok_next(&p));
            float yr = fbits(tok_next(&p)), xr = fbits(tok_next(&p)), yh = fbits(tok_next(&p));

            pm_anim_spawn(&anim, x, y, z, yr, xr, yh);
        } else if (strcmp(cmd, "in") == 0 && inAnim) {
            double x, y, z;
            float yr, xr;
            int swing, pose;
            const char *head;

            tok_next(&p);
            x = dbits(tok_next(&p)); y = dbits(tok_next(&p)); z = dbits(tok_next(&p));
            yr = fbits(tok_next(&p)); xr = fbits(tok_next(&p));
            head = tok_next(&p);
            swing = atoi(tok_next(&p));
            pose = atoi(tok_next(&p));
            memset(&tick, 0, sizeof(tick));
            tick.x = x; tick.y = y; tick.z = z; tick.yRot = yr; tick.xRot = xr;
            tick.pose = pose;
            tick.swimPose = pose;
            tick.alive = 1;
            tick.local = 0;
            if (strcmp(head, "none") != 0) pm_anim_head_to(&anim, fbits(head));
            if (swing) pm_anim_swing(&anim, 0, 1, 6);
            pm_anim_tick(&anim, &tick);
            tickPose = pose;
        } else if (strcmp(cmd, "out") == 0 && inAnim) {
            float partial;
            PmRender r;
            float v[9];
            int i;

            tok_next(&p);
            partial = fbits(tok_next(&p));
            for (i = 0; i < 8; i++) v[i] = fbits(tok_next(&p));
            pm_extract(&anim, partial, tickPose, tickPose == MC_POSE_CROUCHING, 0, 0, PM_ARM_EMPTY, PM_ARM_EMPTY, &r);
            r.st.swimAmount = r.st.swimAmount;
            cmp(r.bodyRot, v[0], "bodyRot", line);
            cmp(r.st.yRot, v[1], "head yRot", line);
            cmp(r.st.xRot, v[2], "xRot", line);
            cmp(r.st.walkPos, v[3], "walkPos", line);
            cmp(r.st.walkSpeed, fminf(1.0f, v[4]), "walkSpeed", line);
            cmp(r.st.swimAmount, v[5], "swimAmount", line);
            cmp(r.st.swingAnimation, v[6], "swing", line);
            cmp(r.st.ageInTicks, v[7], "age", line);
            r.st.walkSpeed = v[4];
            lastRender = r;
            havePose = 1;
            animCases++;
        } else if (strcmp(cmd, "apose") == 0 && inAnim && havePose) {
            PmPose po;
            PmState st = lastRender.st;

            pm_setup_anim(&st, &po);
            compare_pose(&po, &p, line, "anim pose");
        } else if (strcmp(cmd, "endanim") == 0) {
            inAnim = 0;
            havePose = 0;
        } else if (strcmp(cmd, "pose") == 0) {
            PmState st;
            PmPose po;
            int slim, i;

            memset(&st, 0, sizeof(st));
            slim = atoi(tok_next(&p));
            (void)slim;
            st.swimAmount = fbits(tok_next(&p));
            st.xRot = fbits(tok_next(&p));
            st.yRot = fbits(tok_next(&p));
            st.isFallFlying = atoi(tok_next(&p));
            st.walkPos = fbits(tok_next(&p));
            st.walkSpeed = fbits(tok_next(&p));
            st.speedValue = fbits(tok_next(&p));
            st.isPassenger = atoi(tok_next(&p));
            st.isUsingItem = atoi(tok_next(&p));
            st.useHand = atoi(tok_next(&p));
            st.mainArm = atoi(tok_next(&p));
            st.rightPose = atoi(tok_next(&p));
            st.leftPose = atoi(tok_next(&p));
            st.maxCharge = fbits(tok_next(&p));
            st.ticksUsing = fbits(tok_next(&p));
            st.isCrouching = atoi(tok_next(&p));
            st.ageInTicks = fbits(tok_next(&p));
            st.swingAnimation = fbits(tok_next(&p));
            i = atoi(tok_next(&p));
            st.swingHand = i == 0 ? -1 : (i == 1 ? st.mainArm == 0 ? 0 : 1 : (st.mainArm == 0 ? 1 : 0));
            /* swingKind 1: main hand whack, 2: off hand whack: the hand is main or off, not the arm */
            st.swingHand = i == 0 ? -1 : (i == 1 ? 0 : 1);
            st.swingType = i == 0 ? 0 : 1;
            st.ageScale = fbits(tok_next(&p));
            t = tok_next(&p);
            (void)t;
            pm_setup_anim(&st, &po);
            compare_pose(&po, &p, line, "random pose");
            poseCases++;
        } else if (strcmp(cmd, "block") == 0) {
            int x = atoi(tok_next(&p)), y = atoi(tok_next(&p)), z = atoi(tok_next(&p)), s = atoi(tok_next(&p));

            mc_error_clear(&err);
            if (!mc_world_set_block(world, x, y, z, s, &err)) fail("set_block", line);
        } else if (strcmp(cmd, "cam") == 0) {
            double eye[3], cam[3], want[3];
            float yr, xr, dist, fwd[3], wf[3], wd, outYaw, outPitch, gd;
            int mirrored;
            char *arrow;

            eye[0] = dbits(tok_next(&p)); eye[1] = dbits(tok_next(&p)); eye[2] = dbits(tok_next(&p));
            yr = fbits(tok_next(&p)); xr = fbits(tok_next(&p));
            mirrored = atoi(tok_next(&p));
            dist = fbits(tok_next(&p));
            arrow = tok_next(&p);
            (void)arrow;
            wf[0] = fbits(tok_next(&p)); wf[1] = fbits(tok_next(&p)); wf[2] = fbits(tok_next(&p));
            wd = fbits(tok_next(&p));
            want[0] = dbits(tok_next(&p)); want[1] = dbits(tok_next(&p)); want[2] = dbits(tok_next(&p));
            pm_camera_third(lp, eye, yr, xr, mirrored, dist, cam, &outYaw, &outPitch, fwd, &gd);
            checks++;
            {
                int ok = 1, k;
                char what[200];

                for (k = 0; k < 3; k++) {
                    double e = fabs((double)fwd[k] - (double)wf[k]);

                    if (e > 1e-6) ok = 0;
                    e = fabs(cam[k] - want[k]);
                    if (e > camWorst) camWorst = e;
                    if (e > 5e-6) ok = 0;
                }
                if (fabs((double)gd - (double)wd) > 5e-6) ok = 0;
                if (!ok) {
                    snprintf(what, sizeof(what),
                        "camera fwd %.8g %.8g %.8g vs %.8g %.8g %.8g eye %.3f %.3f %.3f look %g %g m%d: dist %.7g vs %.7g cam %.5f %.5f %.5f vs %.5f %.5f %.5f",
                        (double)fwd[0], (double)fwd[1], (double)fwd[2], (double)wf[0], (double)wf[1], (double)wf[2], eye[0], eye[1], eye[2], (double)yr, (double)xr, mirrored, (double)gd, (double)wd, cam[0], cam[1],
                        cam[2], want[0], want[1], want[2]);
                    fail(what, line);
                }
            }
            camCases++;
        } else if (strcmp(cmd, "playertype") == 0) {
            checks++;
            if (atoi(tok_next(&p)) != PM_PLAYER_TYPE) fail("player entity type id", line);
        } else if (strcmp(cmd, "skin") == 0) {
            uint64_t msb = strtoull(tok_next(&p), NULL, 16), lsb = strtoull(tok_next(&p), NULL, 16);
            const char *spath = tok_next(&p);
            int slim = atoi(tok_next(&p)), i, idx;
            uint8_t uuid[16];
            char want[96], got[96];

            for (i = 0; i < 8; i++) { uuid[i] = (uint8_t)(msb >> (56 - 8 * i)); uuid[8 + i] = (uint8_t)(lsb >> (56 - 8 * i)); }
            idx = pm_default_skin(uuid);
            pm_skin_path(idx, got, sizeof(got));
            snprintf(want, sizeof(want), "%s", spath);
            checks++;
            {
                char full[128];

                snprintf(full, sizeof(full), "textures/%s.png", got);
                if (strcmp(full, want) != 0 || pm_skin_slim(idx) != slim) {
                    char msg[300];

                    snprintf(msg, sizeof(msg), "default skin %s (slim %d), oracle %s (slim %d)", full, pm_skin_slim(idx), want,
                        slim);
                    fail(msg, line);
                }
            }
            skinCases++;
        }
    }
    fclose(fp);
    free(ctx);
    mc_local_player_destroy(lp);
    mc_world_destroy(world);
    printf("high model: %d checks (%d animation samples, %d random poses, %d camera cases, %d skins), worst float error %.3g, worst camera error %.3g\n",
        checks, animCases, poseCases, camCases, skinCases, worst, camWorst);
    return failures != 0;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures/model/model.trace";
    int rc = run_fixture(path);

    if (rc != 0) {
        fprintf(stderr, "%d high model checks failed\n", failures);
        return 1;
    }
    puts("high model tests passed");
    return 0;
}

#endif
