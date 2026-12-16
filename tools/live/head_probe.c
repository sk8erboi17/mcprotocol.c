/* Offline probe: bakes the player_head item model in several display contexts and
 * dumps what the HUD pipeline produces, so the head rendering bugs can be read
 * off numbers instead of screenshots. Not part of the test suite. */
#include "render.m"
#include <stdio.h>

static void dump(HMesher *m, const char *name, int ctx)
{
    HItemMesh mesh;
    int pi, qi;

    memset(&mesh, 0, sizeof(mesh));
    if (!hud_item_mesh(m, name, ctx, &mesh)) {
        printf("%s ctx=%d: NO MESH\n", name, ctx);
        return;
    }
    printf("%s ctx=%d: np=%d\n", name, ctx, mesh.np);
    for (pi = 0; pi < mesh.np; pi++) {
        const HItemPart *part = &mesh.part[pi];
        int d;

        printf("  part %d: nq=%d gui_front=%d", pi, part->nq, part->gui_front);
        for (d = 0; d < HD_COUNT; d++) {
            printf(" | %s p=%d r=%.0f,%.0f,%.0f t=%.1f,%.1f,%.1f s=%.2f",
                HD_NAME[d], part->disp[d].present,
                (double)part->disp[d].rot[0], (double)part->disp[d].rot[1], (double)part->disp[d].rot[2],
                (double)part->disp[d].tr[0], (double)part->disp[d].tr[1], (double)part->disp[d].tr[2],
                (double)part->disp[d].sc[0]);
        }
        printf("\n");
        for (qi = 0; qi < part->nq && qi < 3; qi++) {
            const Quad *q = &part->q[qi];
            int k;

            printf("    q%d dir=%d tint=%d layer=%d uv0=(%.4f,%.4f) uv2=(%.4f,%.4f) p0=(%.3f,%.3f,%.3f) p2=(%.3f,%.3f,%.3f)\n",
                qi, q->dir, q->tint, q->layer,
                (double)q->uv[0][0], (double)q->uv[0][1], (double)q->uv[2][0], (double)q->uv[2][1],
                (double)q->p[0][0], (double)q->p[0][1], (double)q->p[0][2],
                (double)q->p[2][0], (double)q->p[2][1], (double)q->p[2][2]);
            for (k = 0; k < 4; k++) (void)k;
        }
    }
}

int main(void)
{
    char assets[1100], path[1200];
    HBlocks *blocks;
    HMesher *m;
    Sprite *sp;

    const char *cands[2];
    int ci;

    cands[0] = getenv("HIGH_ASSETS");
    cands[1] = "assets";
    for (ci = 0; ci < 2; ci++) {
        char probe[1200];

        if (cands[ci] == NULL || cands[ci][0] == '\0') continue;
        snprintf(probe, sizeof(probe), "%s/reports/blocks.json", cands[ci]);
        {
            FILE *f = fopen(probe, "rb");

            if (f != NULL) { fclose(f); snprintf(assets, sizeof(assets), "%s", cands[ci]); break; }
        }
        if (ci == 1) { puts("no assets"); return 1; }
    }
    snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
    blocks = hb_load(path);
    if (blocks == NULL) { puts("no blocks.json"); return 1; }
    m = hm_create(assets, blocks);
    if (m == NULL) { puts("no mesher"); return 1; }

    sp = get_sprite(m, "block/soul_sand");
    printf("sprite soul_sand: %p missing=%d u=(%.4f..%.4f) v=(%.4f..%.4f)\n",
        (void *)sp, sp ? sp->missing : -1, sp ? (double)sp->u0 : 0.0, sp ? (double)sp->u1 : 0.0,
        sp ? (double)sp->v0 : 0.0, sp ? (double)sp->v1 : 0.0);
    sp = get_sprite(m, "entity/player/wide/steve");
    printf("sprite steve: %p missing=%d u=(%.4f..%.4f) v=(%.4f..%.4f)\n",
        (void *)sp, sp ? sp->missing : -1, sp ? (double)sp->u0 : 0.0, sp ? (double)sp->u1 : 0.0,
        sp ? (double)sp->v0 : 0.0, sp ? (double)sp->v1 : 0.0);

    dump(m, "minecraft:player_head", HC_GUI);
    dump(m, "minecraft:player_head", HC_FP_RIGHT);
    dump(m, "minecraft:stone", HC_FP_RIGHT);
    hm_destroy(m);
    hb_free(blocks);
    return 0;
}
