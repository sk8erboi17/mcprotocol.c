/* HIGH entity model tests: the ENTITY MODELS region of render.m (the generated LayerDefinition tables, the cuboid
 * geometry and the setupAnim ports) against tests/fixtures/entitymodel/entitymodel.trace, which
 * tools/entity_model_oracle writes from the real 26.3 model classes. Pure C: render.m is included with
 * RENDER_NO_METAL and api.c is linked. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high entity (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures, checks;
static double worst;

static void fail(const char *what, int line)
{
    if (failures < 40) fprintf(stderr, "FAIL high entity: %s (fixture line %d)\n", what, line);
    failures++;
}

static float fbits(const char *s)
{
    uint32_t u = (uint32_t)strtoul(s, NULL, 16);
    float f;

    memcpy(&f, &u, 4);
    return f;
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
        char msg[200];

        snprintf(msg, sizeof(msg), "%s: %.9g, oracle %.9g", what, (double)mine, (double)oracle);
        fail(msg, line);
        return 0;
    }
    return 1;
}

static int split(char *line, char **tok, int max)
{
    int n = 0;
    char *p = strtok(line, " \t\r\n");

    while (p != NULL && n < max) { tok[n++] = p; p = strtok(NULL, " \t\r\n"); }
    return n;
}

static void set_state(EmState *s, const char *name, const char *val)
{
    float f = fbits(val);
    int i = atoi(val);

    if (strcmp(name, "xRot") == 0) s->xRot = f;
    else if (strcmp(name, "yRot") == 0) s->yRot = f;
    else if (strcmp(name, "walkAnimationPos") == 0) s->walkAnimationPos = f;
    else if (strcmp(name, "walkAnimationSpeed") == 0) s->walkAnimationSpeed = f;
    else if (strcmp(name, "ageInTicks") == 0) s->ageInTicks = f;
    else if (strcmp(name, "ageScale") == 0) s->ageScale = f;
    else if (strcmp(name, "scale") == 0) s->scale = f;
    else if (strcmp(name, "isBaby") == 0) s->isBaby = i;
    else if (strcmp(name, "headEatPositionScale") == 0) s->headEatPositionScale = f;
    else if (strcmp(name, "headEatAngleScale") == 0) s->headEatAngleScale = f;
    else if (strcmp(name, "flap") == 0) s->flap = f;
    else if (strcmp(name, "flapSpeed") == 0) s->flapSpeed = f;
    else if (strcmp(name, "swelling") == 0) s->swelling = f;
    else if (strcmp(name, "isUnhappy") == 0) s->isUnhappy = i;
    else if (strcmp(name, "isInWater") == 0) s->isInWater = i;
    else if (strcmp(name, "isMoving") == 0) s->isMoving = i;
    else if (strcmp(name, "isOnLand") == 0) s->isOnLand = i;
    else if (strcmp(name, "isLayingEgg") == 0) s->isLayingEgg = i;
    else if (strcmp(name, "hasEgg") == 0) s->hasEgg = i;
    else if (strcmp(name, "tentacleAngle") == 0) s->tentacleAngle = f;
    else if (strcmp(name, "attackTicksRemaining") == 0) s->attackTicksRemaining = f;
    else if (strcmp(name, "offerFlowerTick") == 0) s->offerFlowerTick = i;
    else if (strcmp(name, "flapTime") == 0) s->flapTime = f;
    else if (strcmp(name, "standScale") == 0) s->standScale = f;
    else if (strcmp(name, "attackAnimationRemainingTicks") == 0) s->attackAnimationRemainingTicks = i;
    else if (strcmp(name, "entityId") == 0) s->entityId = i;
    else if (strcmp(name, "isHoldingItem") == 0) s->isHoldingItem = i;
    else if (strcmp(name, "isAngry") == 0) s->isAngry = i;
    else if (strcmp(name, "isSitting") == 0) s->isSitting = i;
    else if (strcmp(name, "tailAngle") == 0) s->tailAngle = f;
    else if (strcmp(name, "headRollAngle") == 0) s->headRollAngle = f;
    else if (strcmp(name, "shakeAnim") == 0) s->shakeAnim = f;
    else if (strcmp(name, "invulnerableTicks") == 0) s->invulnerableTicks = f;
    else if (strcmp(name, "isPowered") == 0) s->isPowered = i;
    else if (strncmp(name, "xHeadRots_", 10) == 0) s->xHeadRots[atoi(name + 10)] = f;
    else if (strncmp(name, "yHeadRots_", 10) == 0) s->yHeadRots[atoi(name + 10)] = f;
    else if (strcmp(name, "spikesAnimation") == 0) s->spikesAnimation = f;
    else if (strcmp(name, "tailAnimation") == 0) s->tailAnimation = f;
    else if (strcmp(name, "peekAmount") == 0) s->peekAmount = f;
    else if (strcmp(name, "yHeadRot") == 0) s->yHeadRot = f;
    else if (strcmp(name, "yBodyRot") == 0) s->yBodyRot = f;
    else if (strcmp(name, "showsBottom") == 0) s->showsBottom = i;
    else if (strcmp(name, "partialTicks") == 0) s->partialTicks = f;
    else if (strcmp(name, "isLandingOrTakingOff") == 0) s->isLandingOrTakingOff = i;
    else if (strcmp(name, "distanceToEgg") == 0) { uint64_t u = strtoull(val, NULL, 16); memcpy(&s->distanceToEgg, &u, 8); }
    else if (strncmp(name, "hist_", 5) == 0) {
        int d = atoi(name + 5);
        const char *comma = strchr(val, ',');
        uint64_t u = strtoull(val, NULL, 16);

        memcpy(&s->histY[d], &u, 8);
        s->histYRot[d] = comma != NULL ? fbits(comma + 1) : 0.0f;
    }
    else if (strcmp(name, "tendrilAnimation") == 0) s->tendrilAnimation = f;
    else if (strcmp(name, "heartAnimation") == 0) s->heartAnimation = f;
    else if (strcmp(name, "attackAnimationState") == 0) { s->kfOn[0] = i >= 0; s->kfStart[0] = i; }
    else if (strcmp(name, "sonicBoomAnimationState") == 0) { s->kfOn[1] = i >= 0; s->kfStart[1] = i; }
    else if (strcmp(name, "diggingAnimationState") == 0) { s->kfOn[2] = i >= 0; s->kfStart[2] = i; }
    else if (strcmp(name, "emergeAnimationState") == 0) { s->kfOn[3] = i >= 0; s->kfStart[3] = i; }
    else if (strcmp(name, "roarAnimationState") == 0) { s->kfOn[4] = i >= 0; s->kfStart[4] = i; }
    else if (strcmp(name, "sniffAnimationState") == 0) { s->kfOn[5] = i >= 0; s->kfStart[5] = i; }
}

/* the index of the Mojang accessor named like the oracle's meta line */
static int meta_index(const char *name)
{
    static const struct { const char *n; int v; } M[] = {
        {"Mob.DATA_MOB_FLAGS_ID", EMD_MOB_FLAGS}, {"AgeableMob.DATA_BABY_ID", EMD_BABY},
        {"animal.sheep.Sheep.DATA_WOOL_ID", EMD_SHEEP_WOOL}, {"monster.Creeper.DATA_SWELL_DIR", EMD_CREEPER_SWELL_DIR},
        {"monster.Creeper.DATA_IS_POWERED", EMD_CREEPER_POWERED}, {"monster.Creeper.DATA_IS_IGNITED", EMD_CREEPER_IGNITED},
        {"animal.pig.Pig.DATA_VARIANT_ID", EMD_PIG_VARIANT}, {"animal.cow.Cow.DATA_VARIANT_ID", EMD_COW_VARIANT},
        {"animal.chicken.Chicken.DATA_VARIANT_ID", EMD_CHICKEN_VARIANT}, {"animal.cow.MushroomCow.DATA_TYPE", EMD_MOOSHROOM_TYPE},
        {"npc.villager.AbstractVillager.DATA_UNHAPPY_COUNTER", EMD_VILLAGER_UNHAPPY},
        {"npc.villager.Villager.DATA_VILLAGER_DATA", EMD_VILLAGER_DATA},
        {"monster.zombie.ZombieVillager.DATA_VILLAGER_DATA", EMD_ZOMBIE_VILLAGER_DATA},
        {"TamableAnimal.DATA_FLAGS_ID", EMD_TAMABLE_FLAGS}, {"animal.wolf.Wolf.DATA_VARIANT_ID", EMD_WOLF_VARIANT},
        {"monster.Ghast.DATA_IS_CHARGING", EMD_GHAST_CHARGING}, {"monster.Phantom.ID_SIZE", EMD_PHANTOM_SIZE},
        {"monster.cubemob.AbstractCubeMob.ID_SIZE", EMD_CUBE_SIZE}, {"monster.Enderman.DATA_CREEPY", EMD_ENDERMAN_CREEPY},
        {"animal.polarbear.PolarBear.DATA_STANDING_ID", EMD_POLAR_STANDING},
        {"boss.wither.WitherBoss.DATA_TARGET_A", EMD_WITHER_TARGET_A}, {"boss.wither.WitherBoss.DATA_TARGET_B", EMD_WITHER_TARGET_A + 1},
        {"boss.wither.WitherBoss.DATA_TARGET_C", EMD_WITHER_TARGET_A + 2}, {"boss.wither.WitherBoss.DATA_ID_INV", EMD_WITHER_INV},
        {"monster.Guardian.DATA_ID_MOVING", EMD_GUARDIAN_MOVING}, {"monster.Guardian.DATA_ID_ATTACK_TARGET", EMD_GUARDIAN_TARGET},
        {"monster.Shulker.DATA_ATTACH_FACE_ID", EMD_SHULKER_FACE}, {"monster.Shulker.DATA_PEEK_ID", EMD_SHULKER_PEEK},
        {"monster.Shulker.DATA_COLOR_ID", EMD_SHULKER_COLOR}, {"boss.enderdragon.EnderDragon.DATA_PHASE", EMD_DRAGON_PHASE},
        {"monster.warden.Warden.CLIENT_ANGER_LEVEL", EMD_WARDEN_ANGER}, {"boss.enderdragon.EndCrystal.DATA_BEAM_TARGET", EMD_CRYSTAL_BEAM},
        {"boss.enderdragon.EndCrystal.DATA_SHOW_BOTTOM", EMD_CRYSTAL_BOTTOM}, {"projectile.hurtingprojectile.WitherSkull.DATA_DANGEROUS", EMD_SKULL_DANGEROUS},
    };
    size_t i;

    for (i = 0; i < sizeof(M) / sizeof(M[0]); i++) if (strcmp(M[i].n, name) == 0) return M[i].v;
    return -1;
}

int main(void)
{
    FILE *f = fopen("tests/fixtures/entitymodel/entitymodel.trace", "r");
    char line[4096];
    int lineno = 0;
    const EmLayer *layer = NULL;
    int partIndex = 0, cubeIndex = -1, polyIndex = 0, np = 0, metas = 0, polys = 0, poses = 0, anims = 0;
    EmPoly polyBuf[6];
    const EmCube *cube = NULL;
    EmState st;
    EmPose pose;
    EmAnimFn fn = NULL;
    const EmLayer *alayer = NULL;
    int poseIndex = 0, haveAnim = 0;

    if (f == NULL) f = fopen("../tests/fixtures/entitymodel/entitymodel.trace", "r");
    if (f == NULL) { fputs("FAIL high entity: fixture missing\n", stderr); return 1; }
    while (fgets(line, sizeof(line), f) != NULL) {
        char *tok[64], copy[4096];
        int n;

        lineno++;
        if (line[0] == '#') continue;
        snprintf(copy, sizeof(copy), "%s", line);
        n = split(copy, tok, 64);
        if (n == 0) continue;
        if (strcmp(tok[0], "layer") == 0 && n == 2) {
            layer = em_layer(strncmp(tok[1], "minecraft:", 10) == 0 ? tok[1] + 10 : tok[1]);
            if (layer == NULL) fail("layer missing in the tables", lineno);
            partIndex = -1; cubeIndex = -1;
        } else if (strcmp(tok[0], "part") == 0 && n == 11 && layer != NULL) {
            char path[128];
            const EmPart *pt;
            int k;

            partIndex++;
            cubeIndex = -1;
            if (partIndex >= layer->nparts) { fail("more parts than the table has", lineno); continue; }
            pt = em_part(layer, partIndex);
            em_part_path(layer, partIndex, path, sizeof(path));
            checks++;
            if (strcmp(path, tok[1]) != 0) { fail("part path", lineno); continue; }
            for (k = 0; k < 9; k++) cmp(pt->pose[k], fbits(tok[2 + k]), "part pose", lineno);
        } else if (strcmp(tok[0], "cube") == 0 && layer != NULL && partIndex >= 0 && partIndex < layer->nparts) {
            const EmPart *pt = em_part(layer, partIndex);

            cubeIndex++;
            polyIndex = 0;
            checks++;
            if (cubeIndex >= pt->ncubes) { fail("more cubes than the table has", lineno); cube = NULL; continue; }
            cube = &EM_CUBES[pt->cube0 + cubeIndex];
            np = em_cube_polys(layer, cube, polyBuf);
            if (np != atoi(tok[1])) { fail("polygon count", lineno); cube = NULL; }
        } else if (strcmp(tok[0], "poly") == 0 && cube != NULL && n == 24) {
            int k, c;

            if (polyIndex >= np) { fail("more polygons", lineno); continue; }
            for (k = 0; k < 4; k++) for (c = 0; c < 5; c++) cmp(polyBuf[polyIndex].v[k][c], fbits(tok[1 + k * 5 + c]), "vertex", lineno);
            for (c = 0; c < 3; c++) cmp(polyBuf[polyIndex].n[c], fbits(tok[21 + c]), "normal", lineno);
            polyIndex++;
            polys++;
        } else if (strcmp(tok[0], "meta") == 0 && n == 3) {
            int want = meta_index(tok[1]);

            metas++;
            checks++;
            if (want >= 0 && want != atoi(tok[2])) { fail(tok[1], lineno); }
        } else if (strcmp(tok[0], "anim") == 0 && n == 3) {
            const char *key = strncmp(tok[2], "minecraft:", 10) == 0 ? tok[2] + 10 : tok[2];

            memset(&st, 0, sizeof(st));
            st.scale = 1.0f;
            alayer = em_layer(key);
            fn = em_anim_by_name(tok[1]);
            haveAnim = alayer != NULL && fn != NULL;
            if (!haveAnim) fail("anim case without layer or function", lineno);
            poseIndex = 0;
            anims++;
        } else if (strcmp(tok[0], "state") == 0 && haveAnim) {
            int k;

            for (k = 1; k < n; k++) {
                char *eq = strchr(tok[k], '=');

                if (eq != NULL) { *eq = '\0'; set_state(&st, tok[k], eq + 1); }
            }
            em_pose_reset(alayer, &pose);
            fn(alayer, &pose, &st);
        } else if (strcmp(tok[0], "pose") == 0 && n == 11 && haveAnim) {
            char path[128];
            int k;

            if (poseIndex >= alayer->nparts) { fail("more poses than parts", lineno); continue; }
            em_part_path(alayer, poseIndex, path, sizeof(path));
            checks++;
            if (strcmp(path, tok[1]) != 0) { fail("pose path", lineno); continue; }
            for (k = 0; k < 9; k++) {
                char what[160];

                snprintf(what, sizeof(what), "%s %s pose[%d]", tok[1], alayer->name, k);
                cmp(pose.v[poseIndex][k], fbits(tok[2 + k]), what, lineno);
            }
            poseIndex++;
            poses++;
        }
    }
    fclose(f);
    printf("high entity: %d checks, %d layers, %d polygons, %d metas, %d anim cases, %d poses, worst %.3g\n", checks, EM_NLAYERS,
        polys, metas, anims, poses, worst);
    if (failures != 0) {
        fprintf(stderr, "FAIL high entity: %d failures\n", failures);
        return 1;
    }
    puts("PASS high entity");
    return 0;
}

#endif
