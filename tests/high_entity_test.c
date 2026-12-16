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

static void check_model(int condition, const char *what)
{
    checks++;
    if (!condition) fail(what, 0);
}

static void spawn_model(PmCtx *players, EmCtx *mobs, McWorld *world, int32_t id, int32_t type)
{
    unsigned char bytes[64];
    McPacket packet;
    McUuid uuid = {{0}};
    McError error;

    uuid.bytes[15] = (uint8_t)id;
    mc_packet_init(&packet, bytes, sizeof(bytes));
    check_model(mc_packet_varint(&packet, id) && mc_packet_uuid(&packet, &uuid) &&
        mc_packet_varint(&packet, type) && mc_packet_double(&packet, 1.0) &&
        mc_packet_double(&packet, 64.0) && mc_packet_double(&packet, 2.0) &&
        mc_packet_u8(&packet, 0) && mc_packet_u8(&packet, 0) && mc_packet_u8(&packet, 64) &&
        mc_packet_u8(&packet, 32) && mc_packet_varint(&packet, 0), "encode add_entity");
    if (world) check_model(mc_world_apply_packet(world, 1, bytes, packet.length, &error), "spawn in world");
    pm_on_packet(players, 1, bytes, packet.length);
    em_on_packet(mobs, 1, bytes, packet.length);
}

static int32_t item_id_for_test(const char *key)
{
    for (int32_t id = 1; id < HUD_ITEM_CACHE; id++) {
        const char *name = mc_item_key(id);
        if (name && !strcmp(name, key)) return id;
    }
    fail(key, 0);
    return 0;
}

static void equip_hand(PmCtx *players, McWorld *world, uint8_t slot, const char *key, const char *charge)
{
    unsigned char bytes[64];
    McPacket packet;
    McError error;
    mc_packet_init(&packet, bytes, sizeof(bytes));
    check_model(mc_packet_varint(&packet, 12) && mc_packet_u8(&packet, slot) &&
        mc_packet_varint(&packet, key ? 1 : 0), "equipment header");
    if (key) check_model(mc_packet_varint(&packet, item_id_for_test(key)) &&
        mc_packet_varint(&packet, charge ? 1 : 0) && mc_packet_varint(&packet, 0), "equipment item");
    if (charge) check_model(mc_packet_varint(&packet, 51) && mc_packet_varint(&packet, 1) &&
        mc_packet_varint(&packet, 1) && mc_packet_varint(&packet, item_id_for_test(charge)) &&
        mc_packet_varint(&packet, 0) && mc_packet_varint(&packet, 0), "charged stack");
    check_model(mc_world_apply_packet(world, 104, bytes, packet.length, &error), "world equipment");
    pm_on_packet(players, 104, bytes, packet.length);
}

static void test_player_use(PmCtx *players, McWorld *world)
{
    PmEnt *e = pm_find(players, 12);
    PmRender render;
    PmPose pose;
    const unsigned char start[] = {12, 0,0,0, 8,0,1, 255};
    const unsigned char off[] = {12, 8,0,3, 255};
    const unsigned char left[] = {12, 15,42,0, 255};
    const unsigned char stop[] = {12, 8,0,0, 255};
    if (!e) { fail("missing test player", 0); return; }
    pm_on_packet(players, 101, start, sizeof(start));
    pm_player_state(e, 0, &render);
    check_model(!render.st.isUsingItem, "metadata before equipment");
    equip_hand(players, world, 0, "minecraft:bow", NULL);
    for (int i = 0; i < 18; i++) pm_tick(players, NULL, world, NULL, NULL, 0, NULL);
    pm_on_packet(players, 101, start, sizeof(start));
    equip_hand(players, world, 0, "minecraft:bow", NULL);
    equip_hand(players, world, 1, "minecraft:shield", NULL);
    pm_player_state(e, 0.5f, &render);
    check_model(render.st.isUsingItem && !render.st.useHand && render.st.rightPose == PM_ARM_BOW &&
        render.st.ticksUsing == 18.5f && render.st.leftPose == PM_ARM_ITEM, "duplicate packets preserve bow draw");
    pm_setup_anim(&render.st, &pose);
    check_model(pose.p[PM_LARM].rx < -1.4f && pose.p[PM_RARM].rx < -1.4f, "both arms lifted for bow");
    pm_on_packet(players, 101, off, sizeof(off));
    pm_player_state(e, 0, &render);
    check_model(render.st.leftPose == PM_ARM_BLOCK && render.st.useHand == 1 && e->useTicks == 0,
        "change active hand without idle tick");
    pm_on_packet(players, 101, left, sizeof(left));
    equip_hand(players, world, 1, "minecraft:bow", NULL);
    pm_player_state(e, 0, &render);
    check_model(render.st.rightPose == PM_ARM_BOW && render.st.leftPose == PM_ARM_ITEM, "left-handed offhand bow");
    pm_on_packet(players, 101, start, sizeof(start));
    pm_player_state(e, 0, &render);
    check_model(render.st.leftPose == PM_ARM_BOW && render.st.rightPose == PM_ARM_ITEM, "left-handed main bow");
    pm_tick(players, NULL, world, NULL, NULL, 0, NULL);
    equip_hand(players, world, 0, "minecraft:crossbow", NULL);
    pm_player_state(e, 0, &render);
    check_model(render.st.leftPose == PM_ARM_CROSSBOW_CHARGE && e->useTicks == 0, "new item restarts use");
    pm_on_packet(players, 101, stop, sizeof(stop));
    equip_hand(players, world, 0, "minecraft:crossbow", "minecraft:firework_rocket");
    pm_tick(players, NULL, world, NULL, NULL, 0, NULL);
    pm_player_state(e, 0, &render);
    check_model(!render.st.isUsingItem && render.st.leftPose == PM_ARM_CROSSBOW_HOLD &&
        e->hand[0].charge == HUD_CHARGE_ROCKET, "loaded component survives world tick");
    static const struct { const char *key; int pose; } actions[] = {
        {"minecraft:trident", PM_ARM_TRIDENT}, {"minecraft:spyglass", PM_ARM_SPYGLASS},
        {"minecraft:goat_horn", PM_ARM_TOOT_HORN}, {"minecraft:brush", PM_ARM_BRUSH},
        {"minecraft:apple", PM_ARM_EAT}, {"minecraft:potion", PM_ARM_DRINK}
    };
    pm_on_packet(players, 101, start, sizeof(start));
    for (size_t i = 0; i < sizeof(actions)/sizeof(actions[0]); i++) {
        equip_hand(players, world, 0, actions[i].key, NULL);
        pm_player_state(e, 0, &render);
        check_model(render.st.leftPose == actions[i].pose, actions[i].key);
    }
    equip_hand(players, world, 0, NULL, NULL);
    pm_player_state(e, 0, &render);
    check_model(!render.st.isUsingItem && render.st.leftPose == PM_ARM_EMPTY, "unequip cancels pose");
    equip_hand(players, world, 0, "minecraft:bow", NULL);
    pm_on_packet(players, 101, stop, sizeof(stop));
    pm_player_state(e, 0, &render);
    check_model(!render.st.isUsingItem && render.st.leftPose == PM_ARM_ITEM, "release restores idle pose");
}

static void test_level_models(void)
{
    static PmCtx players;
    static EmCtx mobs;
    static PkEngine particles;
    McError error;
    McWorld *world = mc_world_create(-64, 384, &error);

    check_model(world != NULL, "create level");
    if (!world) return;
    pm_init(&players);
    players.perspective = 2;
    mobs.nreg = 1;
    spawn_model(&players, &mobs, NULL, 7, PM_PLAYER_TYPE);
    check_model(players.n == 1 && players.ent[0].a.yRot == 90.0f &&
        players.ent[0].a.yHeadRot == 45.0f, "spawn yaw");
    spawn_model(&players, &mobs, NULL, 7, EMT_COW);
    check_model(!players.n && mobs.n == 1, "player id reused by mob");
    spawn_model(&players, &mobs, NULL, 7, HM_ET_ITEM);
    check_model(!mobs.n && !players.n, "mob id reused by item");

    /* No remove packets. Two stale entries precede a real one in each list. */
    for (int i = 0; i < 3; i++) {
        spawn_model(&players, &mobs, i == 2 ? world : NULL, 10 + i, PM_PLAYER_TYPE);
        spawn_model(&players, &mobs, i == 2 ? world : NULL, 20 + i, EMT_COW);
    }
    pm_tick(&players, NULL, world, NULL, NULL, 0, NULL);
    em_tick(&mobs, world, NULL, NULL);
    check_model(players.n == 1 && players.ent[0].id == 12 && players.ent[0].a.init, "prune missing players");
    check_model(mobs.n == 1 && mobs.ent[0].id == 22 && mobs.ent[0].a.init, "prune missing mobs");

    const uint8_t riders[] = {22, 1, 12}, remove_mount[] = {1, 22};
    for (int replace = 0; replace <= 1; replace++) {
        spawn_model(&players, &mobs, world, 22, EMT_COW);
        check_model(mc_world_apply_packet(world, 109, riders, sizeof(riders), &error), "mount remote player");
        pm_on_packet(&players, 109, riders, sizeof(riders));
        pm_tick(&players, NULL, world, NULL, NULL, 0, NULL);
        check_model(players.ent[0].a.passenger, "mounted pose");
        if (replace) {
            spawn_model(&players, &mobs, world, 22, EMT_COW);
        } else {
            check_model(mc_world_apply_packet(world, 78, remove_mount, sizeof(remove_mount), &error), "remove mount");
            pm_on_packet(&players, 78, remove_mount, sizeof(remove_mount));
            em_on_packet(&mobs, 78, remove_mount, sizeof(remove_mount));
        }
        pm_tick(&players, NULL, world, NULL, NULL, 0, NULL);
        check_model(!players.ent[0].a.passenger, replace ? "stand when vehicle id is reused" : "stand when vehicle despawns");
    }

    test_player_use(&players, world);
    spawn_model(&players, &mobs, world, 12, PM_PLAYER_TYPE);
    const unsigned char swing[] = {12, 1, 1, 6};
    pm_on_packet(&players, 123, swing, sizeof(swing));
    pm_tick(&players, NULL, world, NULL, NULL, 0, NULL);
    check_model(players.ent[0].a.swingActive && players.ent[0].a.swingHand == 1 &&
        !players.ent[0].living && !players.ent[0].useTicks, "swing on spawn and clean reused player");
    players.eyeInit = players.local.a.init = 1;
    players.local.a.passenger = 1;
    players.local.a.hurtTime = 8;
    fx_set_flags(12, 1);
    particles.n = particles.q.pending_n = particles.track[0].active = 1;
    high_reset_level_models(&players, &mobs, &particles);
    check_model(!players.n && !mobs.n && !fx_nent && !particles.n &&
        !particles.q.pending_n && !particles.track[0].active, "drop level models and effects");
    check_model(!players.eyeInit && !players.local.a.init && !players.local.a.passenger && !players.local.a.hurtTime,
        "reset camera, mount and hurt animation");
    check_model(players.built && players.perspective == 2 && mobs.nreg == 1, "preserve assets and settings");
    mc_world_destroy(world);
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

    test_level_models();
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
