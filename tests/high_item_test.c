/* HIGH dropped item tests: the numbers of ItemEntityRenderer / ItemClusterRenderState against
 * tests/fixtures/item/item.txt (tools/item_oracle runs Mojang's 26.3 classes): the rendered
 * amount of a stack, the item id seed, Mth.sin, the bob and spin, the copy offsets of the seeded
 * random and the pose of every copy. The model tests need the Mojang assets ($HIGH_ASSETS,
 * ./assets or $MC_ASSETS) and are skipped without them. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high item (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high item: %s\n", what);
        failures++;
    }
}

static void check_near(float got, float want, float tol, const char *what)
{
    if (!(fabsf(got - want) <= tol)) {
        fprintf(stderr, "FAIL high item: %s: got %.7g want %.7g\n", what, (double)got, (double)want);
        failures++;
    }
}

/* a model of two quads that span a box (the 8 corners), with the given ground display transform */
static void box_mesh(HItemMesh *mesh, Quad q[2], const float mn[3], const float mx[3], const float rot[3],
    const float tr16[3], const float sc[3])
{
    static const int face[2][4][2] = {{{0, 0}, {1, 0}, {1, 1}, {0, 1}}, {{0, 0}, {0, 1}, {1, 1}, {1, 0}}};
    int f, k, c;

    memset(mesh, 0, sizeof(*mesh));
    memset(q, 0, 2 * sizeof(Quad));
    for (f = 0; f < 2; f++) {
        for (k = 0; k < 4; k++) {
            q[f].p[k][0] = face[f][k][0] ? mx[0] : mn[0];
            q[f].p[k][1] = face[f][k][1] ? mx[1] : mn[1];
            q[f].p[k][2] = f == 0 ? mn[2] : mx[2];
        }
        q[f].tint = -1;
    }
    mesh->np = 1;
    mesh->part[0].q = q;
    mesh->part[0].nq = 2;
    mesh->part[0].disp[HD_GROUND].present = 1;
    for (c = 0; c < 3; c++) {
        mesh->part[0].disp[HD_GROUND].rot[c] = rot[c];
        mesh->part[0].disp[HD_GROUND].tr[c] = tr16[c];
        mesh->part[0].disp[HD_GROUND].sc[c] = sc[c];
    }
}

static void test_fixture(void)
{
    FILE *fp = fopen("tests/fixtures/item/item.txt", "r");
    char line[4096];
    int amounts = 0, sines = 0, bobs = 0, rands = 0, clusters = 0, copies = 0, ids = 0;
    HItemMesh mesh;
    Quad quads[2];
    HItemCluster cl;
    float lift = 0.0f, spin = 0.0f, depth = 0.0f;
    int cluster_n = 0, count = 0, seed = 0;

    if (fp == NULL) {
        puts("SKIP high item (tests/fixtures/item/item.txt not found)");
        return;
    }
    memset(&cl, 0, sizeof(cl));
    while (fgets(line, sizeof(line), fp) != NULL) {
        char word[32], name[32];
        int a, b;
        char msg[200];

        if (line[0] == '#') continue;
        if (sscanf(line, "%31s", word) != 1) continue;
        if (strcmp(word, "amount") == 0) {
            if (sscanf(line, "%*s %d %d", &a, &b) == 2) {
                snprintf(msg, sizeof(msg), "rendered amount of %d", a);
                check(hud_item_rendered_amount(a) == b, msg);
                amounts++;
            }
        } else if (strcmp(word, "itemid") == 0) {
            char key[64];

            if (sscanf(line, "%*s %63s %d", key, &a) == 2) {
                const char *k = mc_item_key(a);

                snprintf(msg, sizeof(msg), "item id %d is %s", a, key);
                check(k != NULL && strcmp(k, key) == 0, msg);
                ids++;
            }
        } else if (strcmp(word, "sin") == 0) {
            double x;
            float want;

            if (sscanf(line, "%*s %lf %f", &x, &want) == 2) {
                snprintf(msg, sizeof(msg), "Mth.sin(%g)", x);
                check_near(hud_mth_sin(x), want, 0.0f, msg);
                sines++;
            }
        } else if (strcmp(word, "bobspin") == 0) {
            float age, bo, want_bob, want_spin, bob;

            if (sscanf(line, "%*s %f %f %f %f", &age, &bo, &want_bob, &want_spin) == 4) {
                bob = hud_mth_sin((double)(age / 10.0f + bo)) * 0.1f;
                bob = bob + 0.1f;
                snprintf(msg, sizeof(msg), "bob %g %g", (double)age, (double)bo);
                check_near(bob, want_bob, 0.0f, msg);
                snprintf(msg, sizeof(msg), "spin %g %g", (double)age, (double)bo);
                check_near(age / 20.0f + bo, want_spin, 0.0f, msg);
                bobs++;
            }
        } else if (strcmp(word, "rand") == 0) {
            HJRand r;
            char *p = line;
            int i;

            if (sscanf(line, "%*s %d", &a) == 1) {
                hjr_set_seed(&r, a);
                p = strchr(p + 5, ' ');
                for (i = 0; i < 8 && p != NULL; i++) {
                    char *end;
                    float want = strtof(p, &end);

                    p = end;
                    snprintf(msg, sizeof(msg), "random seed %d draw %d", a, i);
                    check_near(hjr_next_float(&r), want, 0.0f, msg);
                }
                rands++;
            }
        } else if (strcmp(word, "cluster") == 0) {
            float age, bo, bbmin_y, zsize, min_off, bob, sp;
            int amount;
            static const float zero[3] = {0, 0, 0}, one[3] = {1, 1, 1};
            static const float fmin[3] = {0, 0, 7.5f / 16}, fmax[3] = {1, 1, 8.5f / 16};
            float tr[3], sc[3];

            if (sscanf(line, "%*s %31s %d %d %f %f %d %f %f %f %f %f", name, &count, &seed, &age, &bo, &amount,
                    &bbmin_y, &zsize, &min_off, &bob, &sp) != 11) {
                check(false, "cluster line parses");
                continue;
            }
            if (strcmp(name, "flat") == 0) {
                tr[0] = 0; tr[1] = 2; tr[2] = 0; sc[0] = sc[1] = sc[2] = 0.5f;
                box_mesh(&mesh, quads, fmin, fmax, zero, tr, sc);
            } else {
                tr[0] = 0; tr[1] = 3; tr[2] = 0; sc[0] = sc[1] = sc[2] = 0.25f;
                box_mesh(&mesh, quads, zero, one, zero, tr, sc);
            }
            {
                float mn[3], mx[3];

                hud_item_bbox(&mesh, mn, mx);
                snprintf(msg, sizeof(msg), "%s bounding box minY", name);
                check_near(mn[1], bbmin_y, 1e-7f, msg);
                snprintf(msg, sizeof(msg), "%s bounding box depth", name);
                check_near(mx[2] - mn[2], zsize, 1e-7f, msg);
            }
            hud_item_frame(&mesh, age, bo, &lift, &spin, &depth);
            snprintf(msg, sizeof(msg), "%s minOffsetY + bob (lift)", name);
            check_near(lift, bob + min_off, 1e-7f, msg);
            snprintf(msg, sizeof(msg), "%s spin", name);
            check_near(spin, sp, 0.0f, msg);
            hud_item_cluster(depth, count, seed, &cl);
            snprintf(msg, sizeof(msg), "%s cluster of %d: copies", name, count);
            check(cl.n == amount, msg);
            cluster_n = amount;
            clusters++;
        } else if (strcmp(word, "copy") == 0) {
            float m[16], pts[4][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
            int idx, k, p;
            char *s = line;

            if (sscanf(line, "%*s %d", &idx) != 1 || idx >= cluster_n) {
                check(false, "copy index inside the cluster");
                continue;
            }
            s = strchr(s + 5, ' ');
            for (k = 0; k < 16 && s != NULL; k++) {
                char *end;

                m[k] = strtof(s, &end);
                s = end;
            }
            for (p = 0; p < 4; p++) {
                float want[3], got[3];
                int c;

                for (c = 0; c < 3; c++) {
                    want[c] = m[c] * pts[p][0] + m[4 + c] * pts[p][1] + m[8 + c] * pts[p][2] + m[12 + c];
                }
                hud_item_point(&mesh.part[0].disp[HD_GROUND], pts[p], cl.off[idx], spin, lift, got);
                for (c = 0; c < 3; c++) {
                    snprintf(msg, sizeof(msg), "copy %d of %d (count %d) point %d axis %d", idx, cluster_n, count, p, c);
                    check_near(got[c], want[c], 2e-6f, msg);
                }
            }
            copies++;
        }
    }
    fclose(fp);
    check(amounts >= 10 && ids >= 3 && sines >= 10 && bobs >= 20 && rands >= 4 && clusters >= 40 && copies >= 100,
        "item: the oracle fixture was compared");
}

static int find_assets_dir(char *out, size_t size)
{
    const char *candidates[3];
    int i;

    candidates[0] = getenv("HIGH_ASSETS");
    candidates[1] = "assets";
    candidates[2] = getenv("MC_ASSETS");
    for (i = 0; i < 3; i++) {
        char probe[1100];
        FILE *f;

        if (candidates[i] == NULL || candidates[i][0] == '\0') continue;
        snprintf(probe, sizeof(probe), "%s/reports/blocks.json", candidates[i]);
        f = fopen(probe, "rb");
        if (f != NULL) {
            fclose(f);
            snprintf(out, size, "%s", candidates[i]);
            return 1;
        }
    }
    return 0;
}

static void test_model(HMesher *m)
{
    const char *keys[] = {"minecraft:diamond", "minecraft:oak_log", "minecraft:stone"};
    int i, k;

    for (k = 0; k < 3; k++) {
        const HItemMesh *mesh;
        float mn[3], mx[3];

        for (i = 1; i < 1700 && (mc_item_key(i) == NULL || strcmp(mc_item_key(i), keys[k]) != 0); i++) {}
        mesh = hud_item_cached(m, i, HC_GROUND);
        check(mesh != NULL, "ground model resolves");
        if (mesh == NULL) continue;
        hud_item_bbox(mesh, mn, mx);
        if (k == 0) {
            /* item/generated: a 1/16 thick sprite at scale 0.5, lifted 2/16 */
            check_near(mx[2] - mn[2], 0.03125f, 1e-6f, "diamond is flat (depth 1/16 * 0.5)");
            check_near(mn[1], -0.125f, 1e-6f, "diamond lowest point");
        } else {
            /* block/block ground: scale 0.25 */
            check_near(mx[2] - mn[2], 0.25f, 1e-6f, "block item is a 0.25 cube");
            check_near(mn[1], 0.0625f, 1e-6f, "block item lowest point");
        }
    }
}

int main(void)
{
    char assets[1100], path[1200];
    HBlocks *blocks;
    HMesher *m;

    test_fixture();
    if (!find_assets_dir(assets, sizeof(assets))) {
        puts("SKIP high item model tests (no assets: set HIGH_ASSETS or MC_ASSETS)");
    } else {
        snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
        blocks = hb_load(path);
        check(blocks != NULL, "blocks.json loads");
        m = blocks != NULL ? hm_create(assets, blocks) : NULL;
        check(m != NULL, "mesher");
        if (m != NULL) {
            test_model(m);
            hm_destroy(m);
        }
        if (blocks != NULL) hb_free(blocks);
    }
    if (failures != 0) {
        fprintf(stderr, "%d high item checks failed\n", failures);
        return 1;
    }
    puts("high item tests passed");
    return 0;
}

#endif
