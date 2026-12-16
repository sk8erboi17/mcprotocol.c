/* Draws entities and the first person hand with the 1.8.8 code of render.m and compares every quad with what the
 * vanilla renderers sent to OpenGL (tools/render188_gen/FrameOracle188.java writes the input file; needs Java, the
 * 1.8.8 reference and assets188, so it is not part of `make test`). */
#define RENDER_NO_METAL 1
#include "../render.m"

typedef struct { float p[4][3], uv[4][2], c[4][4]; int texture, flags, src, dst; float alpha, light[4][2], overlay[4]; bool done; } Want;
typedef struct { const R1Cmd *cmd; const R1Vert *v; bool done; } Got;
typedef struct { char name[64]; long cases, bad, want, missing, extra; } Tally;

static const uint8_t *in, *in_end;
static char **texture, **sprite;
static int ntexture, nsprite, ntally, verbose;
static bool lights;          /* compare the light of every quad, not only of those that bring their own */
static Tally tally[200];
static long failures, checks;

/* where the entity of the next record stands, and who looks at it: the record before it says so */
static struct {
    bool on;
    R188SceneLight light;
    R188View view;
    uint8_t sky[4096], blk[4096];
    double cam[3], feet[3], was[3];
    float yaw, pitch, eyes, width, height, most;
    int flags;
    char *name;
    R1Ent around[2];         /* the holder of the leash, what it rides */
} place;

static int64_t be(int n)
{
    uint64_t v = 0;

    if (in + n > in_end) { fprintf(stderr, "truncated oracle\n"); exit(2); }
    for (int i = 0; i < n; i++) v = v << 8 | *in++;
    if (n < 8 && (v >> (n * 8 - 1) & 1U) != 0U) v |= ~0ULL << (n * 8);
    return (int64_t)v;
}

static float bef(void) { uint32_t u = (uint32_t)be(4); float f; memcpy(&f, &u, 4); return f; }
static double bed(void) { uint64_t u = (uint64_t)be(8); double d; memcpy(&d, &u, 8); return d; }
static char *bes(void) { int n = (int)be(2); char *s = malloc((size_t)n + 1U); memcpy(s, in, (size_t)n); s[n] = '\0'; in += n; return s; }

static R1Stack bestack(void)
{
    R1Stack s = {0};

    s.id = (int)be(4); s.count = (int)be(4); s.damage = (int)be(4); s.glint = be(1) != 0; s.color = (uint32_t)be(4);
    if (s.id >= 0 && s.count == 0) s.count = 1;
    return s;
}

/* The boxes of the minecart cross the edge of their texture, which the atlas cuts in two. */
static int split(Want *w, int i, int n)
{
    const char *tex = w[i].texture >= 1000 && w[i].texture - 1000 < ntexture ? texture[w[i].texture - 1000] : "";
    Want a = w[i], b = w[i];
    float lo = 9.0f, hi = -9.0f, f;

    if (strcmp(tex, "textures/entity/minecart.png") != 0) return n;
    for (int k = 0; k < 4; k++) { lo = fminf(lo, w[i].uv[k][0]); hi = fmaxf(hi, w[i].uv[k][0]); }
    if (lo > 0.999f || hi < 1.001f) return n;
    f = (1.0f - lo) / (hi - lo);
    for (int k = 0; k < 4; k++) {
        bool high = w[i].uv[k][0] > 1.0f;
        int o = (w[i].uv[(k + 1) & 3][0] > 1.0f) != high ? (k + 1) & 3 : (k + 3) & 3;
        Want *cut = high ? &a : &b;

        cut->uv[k][0] = 1.0f;
        for (int x = 0; x < 3; x++) cut->p[k][x] = w[i].p[k][x] + (w[i].p[o][x] - w[i].p[k][x]) * (high ? 1.0f - f : f);
    }
    w[i] = a;
    w[n] = b;
    return n + 1;
}

/* A shadow goes past the edge of its texture, which is clear there and clamps: cut at the edge, as render.m draws it. */
static void trim(Want *w)
{
    const char *tex = w->texture >= 1000 && w->texture - 1000 < ntexture ? texture[w->texture - 1000] : "";

    if (strcmp(tex, "textures/misc/shadow.png") != 0) return;
    for (int a = 0; a < 2; a++) {
        const Want old = *w;

        for (int k = 0; k < 4; k++) {
            const float u = old.uv[k][a], edge = u < 0.0f ? 0.0f : 1.0f;
            const int o = fabsf(old.uv[(k + 1) & 3][a] - u) > fabsf(old.uv[(k + 3) & 3][a] - u) ? (k + 1) & 3 : (k + 3) & 3;
            const float f = (edge - u) / (old.uv[o][a] - u);

            if (u >= 0.0f && u <= 1.0f) continue;
            if (!(f < 1.0f)) { memset(w->p, 0, sizeof(w->p)); return; }        /* nothing of it shows */
            w->uv[k][a] = edge;
            for (int x = 0; x < 3; x++) w->p[k][x] = old.p[k][x] + (old.p[o][x] - old.p[k][x]) * f;
        }
    }
}

static Want *bequads(int *count)
{
    int n = (int)be(4);
    Want *w = calloc((size_t)n + 9U, sizeof(*w));

    for (int i = 0; i < n; i++) {
        w[i].texture = (int)be(4); w[i].flags = (int)be(2) & 0xFFFF; w[i].src = (int)be(4); w[i].dst = (int)be(4); w[i].alpha = bef();
        for (int k = 0; k < 4; k++) w[i].overlay[k] = bef();
        for (int v = 0; v < 4; v++) {
            for (int k = 0; k < 3; k++) w[i].p[v][k] = bef();
            for (int k = 0; k < 2; k++) w[i].uv[v][k] = bef();
            for (int k = 0; k < 4; k++) w[i].c[v][k] = bef();
            for (int k = 0; k < 2; k++) w[i].light[v][k] = bef();
        }
    }
    for (int i = 0, all = n; i < all && n < all + 8; i++) n = split(w, i, n);
    for (int i = 0; i < n; i++) trim(&w[i]);
    *count = n;
    return w;
}

static bool flat(const Want *w)      /* a box of no thickness has sides without an area */
{
    float a[3], b[3], n[3];

    for (int k = 0; k < 3; k++) { a[k] = w->p[2][k] - w->p[0][k]; b[k] = w->p[3][k] - w->p[1][k]; }
    n[0] = a[1] * b[2] - a[2] * b[1]; n[1] = a[2] * b[0] - a[0] * b[2]; n[2] = a[0] * b[1] - a[1] * b[0];
    return n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 1.0e-9f;
}

/* 0 for the same quad, otherwise what is different, the worst first */
static int differs(HMesher *m, const Want *w, const Got *g, int turn, bool back)
{
    const char *tex = w->texture >= 1000 && w->texture - 1000 < ntexture ? texture[w->texture - 1000] : "";
    bool glint = strstr(tex, "glint") != NULL, item = strcmp(tex, "textures/atlas/blocks.png") == 0;
    char name[128];
    const Sprite *sp = NULL;
    int own = 0;
    float off = 0.0f, slack = strcmp(tex, "textures/misc/shadow.png") == 0 ? 0.5f : 0.03f;         /* where the cut falls is not exact */

    for (int i = 0; i < 4; i++) {
        const R1Vert *v = &g->v[back ? (turn + 4 - i) & 3 : (turn + i) & 3];
        const float at[3] = {v->x, v->y, v->z};

        for (int k = 0; k < 3; k++) if (fabsf(at[k] - w->p[i][k]) > 6.0e-4f * (1.0f + fabsf(w->p[i][k]))) return 9;
    }
    if (back) return 8;
    if (lights && (w->flags & 2) != 0) for (int i = 0; i < 4; i++) {
        const R1Vert *v = &g->v[(turn + i) & 3];

        if (v->blk != r1_light_byte((int)w->light[i][0]) || v->sky != r1_light_byte((int)w->light[i][1])) return 2;
    }
    if (lights && ((w->flags & 2) != 0) != g->cmd->lit) return 2;
    if ((w->flags & 16) == 0 && w->dst != 772) {        /* no texture: a leash, the back of a name */
        for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) if (fabsf((float)g->v[(turn + i) & 3].rgba[k] - w->c[i][k] * 255.0f) > 3.0f) return 5;
        if (w->c[0][3] == 1.0f && g->cmd->blend == R1P_PLAIN) return 0;        /* opaque: blending does nothing */
        return ((w->flags & 1) != 0 && w->src == 770 && w->dst == 771 ? R1P_BLEND : (w->flags & 1) != 0 && w->src == 770 && w->dst == 1 ? R1P_ADD : R1P_PLAIN) == g->cmd->blend ? 0 : 3;
    }
    if ((w->flags & 16) == 0) {        /* the flash of TNT, (src alpha, dst alpha) over an opaque picture */
        for (int k = 0; k < 3; k++) if (fabsf((float)g->v->rgba[k] - w->c[0][k] * w->c[0][3] * 255.0f) > 3.0f) return 5;
        return w->src == 770 && w->dst == 772 && g->cmd->blend == R1P_ADD ? 0 : 3;
    }
    for (int i = R1X_GLINT; i < R1X_COUNT; i++) if (strcmp(tex, R1X_FILE[i]) == 0) own = i;
    if (own != (g->cmd->tex >= R1X_GLINT ? g->cmd->tex : 0)) return 7;
    if (own > R1X_GLINT) {
        for (int i = 0; i < 4; i++) {
            const R1Vert *v = &g->v[(turn + i) & 3];

            if (fabsf(v->u - w->uv[i][0]) > 2.0e-3f || fabsf(v->v - w->uv[i][1]) > 2.0e-3f) return 6;
        }
    } else if (!glint) {
        if (item) {
            int s = (int)floorf((w->uv[0][0] + w->uv[2][0]) / 4.0f);

            snprintf(name, sizeof(name), "%s", s >= 0 && s < nsprite ? sprite[s] : "?");
            off = (float)(s * 2);
        } else snprintf(name, sizeof(name), "%.*s", (int)(strlen(tex) > 13 ? strlen(tex) - 13 : 0), strlen(tex) > 13 ? tex + 9 : "");
        for (int i = 0; i < m->nsprites && sp == NULL; i++) if (strcmp(m->sprites[i].name, name) == 0) sp = &m->sprites[i];
        if (sp == NULL) return 7;
        if (!item && strcmp(tex, "textures/misc/shadow.png") != 0) off = floorf((w->uv[0][0] + w->uv[2][0]) / 2.0f - 1.0e-3f);       /* GL_REPEAT */
        for (int i = 0; i < 4; i++) {
            const R1Vert *v = &g->v[(turn + i) & 3];
            float u = (v->u * (float)ATLAS_SIZE - (float)sp->x) / (float)sp->w, t = (v->v * (float)ATLAS_SIZE - (float)sp->y) / (float)sp->h;

            if (u < -0.01f || u > 1.01f || t < -0.01f || t > 1.01f) return 7;
            if (fabsf(u - (w->uv[i][0] - off)) > slack / (float)sp->w || fabsf(t - w->uv[i][1]) > slack / (float)sp->h) return 6;
        }
    } else if (w->p[0][0] == w->p[0][0] && fabsf(w->uv[0][0] - w->uv[2][0]) < 2.0f) {
        /* the glint of armour has its own coordinates; that of items depends on the atlas */
        if (strstr(tex, "glint") != NULL && w->c[0][0] < 0.45f) for (int i = 0; i < 4; i++) {
            const R1Vert *v = &g->v[(turn + i) & 3];

            if (fabsf(v->u - w->uv[i][0]) > 2.0e-3f || fabsf(v->v - w->uv[i][1]) > 2.0e-3f) return 6;
        }
    }
    /* a shadow is black whatever colour multiplies it; the alpha of what does not blend only has to pass the test */
    for (int i = 0; i < 4; i++) for (int k = strcmp(tex, "textures/misc/shadow.png") == 0 ? 3 : 0; k < 4; k++) {
        const float mine = (float)g->v[(turn + i) & 3].rgba[k], want = k == 3 && (w->flags & 4) != 0 ? 1.0f : w->c[i][k];

        if (fabsf(mine - want * 255.0f) > 3.0f && !(k == 3 && (w->flags & 1) == 0 && want > 0.1f && mine > 25.5f)) return 5;
    }
    /* the constant colour of the combiners: red for a hit, white for a creeper, and how much of it. The alpha is the picture's. */
    if (((w->flags & 4) != 0) != (g->v->overlay != 0)) return 4;
    if ((w->flags & 4) != 0 && (g->v->overlay == 1 ? w->overlay[0] != 1.0f || w->overlay[1] != 0.0f || w->overlay[2] != 0.0f : w->overlay[1] != 1.0f || fabsf((float)(g->v->overlay - 1) / 255.0f - w->overlay[3]) > 1.0e-3f)) return 4;
    if ((w->flags & 128) != 0) for (int i = 0; i < 4; i++) {
        const R1Vert *v = &g->v[(turn + i) & 3];

        if (v->blk != r1_light_byte((int)w->light[i][0]) || v->sky != r1_light_byte((int)w->light[i][1])) return 2;
    }
    if (((w->flags & 64) != 0) != (g->cmd->depth == R1Z_EQUAL)) return 3;
    if ((w->flags & 1) != 0) {
        int blend = w->src == 770 && w->dst == 771 ? R1P_BLEND : w->src == 1 && w->dst == 1 ? R1P_ADD : w->src == 768 && w->dst == 1 ? R1P_GLINT : -1;

        /* a texture without partial alpha looks the same with and without blending */
        if (blend != g->cmd->blend && !(blend == R1P_BLEND && g->cmd->blend == R1P_PLAIN)) return 3;
    } else if (g->cmd->blend != R1P_PLAIN && g->cmd->blend != R1P_BLEND) return 3;
    return 0;
}

static void compare(HMesher *m, const R1Batch *b, Want *w, int nw, const char *label)
{
    static const char *const why[10] = {"", "", "light", "blend or depth state", "hurt overlay", "colour", "texture coordinates", "texture", "winding", "position"};
    int n = 0, at = 0, bad = 0, missing = 0, reason[10] = {0};
    Got *g = calloc(b->n / 4U + 1U, sizeof(*g));
    Tally *t;

    for (int c = 0; c < b->ncmd; c++) for (size_t q = 0; q < b->cmd[c].count; q += 4) g[n++] = (Got){&b->cmd[c], &b->v[b->cmd[c].first + q], false};
    for (at = 0; at < ntally && strcmp(tally[at].name, label) != 0; at++) {}
    t = &tally[at];
    if (at == ntally) { ntally++; snprintf(t->name, sizeof(t->name), "%s", label); }
    t->cases++;
    if (verbose > 2) for (int i = 0, j; i < nw; i = j) {       /* what vanilla drew, in runs */
        for (j = i + 1; j < nw && w[j].texture == w[i].texture && w[j].flags == w[i].flags && memcmp(w[j].light[0], w[i].light[0], sizeof(w[i].light[0])) == 0; j++) {}
        fprintf(stderr, "    %s: %d quads, texture %s, flags %d, blend %d %d, light %.0f %.0f\n", label, j - i, w[i].texture >= 1000 && w[i].texture - 1000 < ntexture ? texture[w[i].texture - 1000] : "?", w[i].flags, w[i].src, w[i].dst,
            (double)w[i].light[0][0], (double)w[i].light[0][1]);
    }
    for (int i = 0; i < nw; i++) {
        int best = 10, where = -1;

        if ((w[i].flags & 32) == 0 || flat(&w[i])) { w[i].done = true; continue; }
        t->want++;
        checks++;
        for (int k = 0; k < n && best > 0; k++) if (!g[k].done) for (int turn = 0; turn < 8 && best > 0; turn++) {
            int d = differs(m, &w[i], &g[k], turn & 3, turn > 3);

            if (d < best) { best = d; where = k; }
        }
        if (best == 0) { g[where].done = true; w[i].done = true; continue; }
        /* some renderers add the same layer twice: the held item of a skeleton */
        for (int k = 0; k < i && best > 0; k++) if (w[k].done && w[k].texture == w[i].texture && w[k].flags == w[i].flags && memcmp(w[k].p, w[i].p, sizeof(w[k].p)) == 0 && memcmp(w[k].uv, w[i].uv, sizeof(w[k].uv)) == 0) best = 0;
        if (best == 0) { w[i].done = true; continue; }
        reason[best < 10 ? best : 9]++;
        missing++;
        if (verbose > 1) {
            const char *tex = w[i].texture >= 1000 && w[i].texture - 1000 < ntexture ? texture[w[i].texture - 1000] : "?";

            fprintf(stderr, "  %s: %s %s p (%.3f %.3f %.3f) (%.3f %.3f %.3f) uv %.3f %.3f colour %.3f %.3f %.3f %.3f flags %d blend %d %d\n", label, why[best < 10 ? best : 9], tex, (double)w[i].p[0][0], (double)w[i].p[0][1],
                (double)w[i].p[0][2], (double)w[i].p[2][0], (double)w[i].p[2][1], (double)w[i].p[2][2], (double)w[i].uv[0][0], (double)w[i].uv[0][1], (double)w[i].c[0][0], (double)w[i].c[0][1], (double)w[i].c[0][2], (double)w[i].c[0][3],
                w[i].flags, w[i].src, w[i].dst);
            if (best < 9) fprintf(stderr, "      mine colour %d %d %d %d uv %.5f %.5f blend %d depth %d overlay %d\n", g[where].v->rgba[0], g[where].v->rgba[1], g[where].v->rgba[2], g[where].v->rgba[3], (double)g[where].v->u, (double)g[where].v->v,
                g[where].cmd->blend, g[where].cmd->depth, g[where].v->overlay);
            if (best == 2) for (int v = 0; v < 4; v++) fprintf(stderr, "      light %.0f %.0f (%d %d), mine %d %d\n", (double)w[i].light[v][0], (double)w[i].light[v][1], r1_light_byte((int)w[i].light[v][0]), r1_light_byte((int)w[i].light[v][1]), g[where].v[v].blk, g[where].v[v].sky);
        }
    }
    t->missing += missing;
    for (int k = 0; k < n; k++) if (!g[k].done) {
        Want x;

        for (int i = 0; i < 4; i++) { x.p[i][0] = g[k].v[i].x; x.p[i][1] = g[k].v[i].y; x.p[i][2] = g[k].v[i].z; }
        if (!flat(&x)) { bad++; if (verbose > 1) fprintf(stderr, "  %s: extra (%.3f %.3f %.3f) (%.3f %.3f %.3f)\n", label, (double)x.p[0][0], (double)x.p[0][1], (double)x.p[0][2], (double)x.p[2][0], (double)x.p[2][1], (double)x.p[2][2]); }
    }
    t->extra += bad;
    if (missing + bad > 0) {
        t->bad++;
        failures++;
        if (verbose > 0 && t->bad <= 3) {
            fprintf(stderr, "%s: %d of %d quads differ, %d extra;", label, missing, nw, bad);
            for (int i = 0; i < 10; i++) if (reason[i] > 0) fprintf(stderr, " %s %d", why[i], reason[i]);
            fprintf(stderr, "\n");
        }
    }
    free(g);
}

static void begin(R188Mesher *r, R1Batch *b)
{
    r1b_reset(b, r->m);
    b->r = r;
    b->ms = 12345.0;
    b->st = (R1Cmd){.blend = R1P_PLAIN, .depth = R1Z_WRITE, .view = R1V_WORLD, .fog = R1F_WORLD, .lit = true, .cull = true, .cutoff = 0.1f};
    r1b_lights(b, &R1MTX_IDENT);
}

/* place() of the oracle: the section at (0, 64, 0), the camera, the name and the leash */
static void stand_in(void)
{
    static Mc188World *world;
    McError err = {0};
    int biome;

    if (world == NULL) world = mc188_world_create(&err);
    if (world == NULL) exit(2);
    biome = (int)be(1) & 255;
    for (int y = 0; y < 16; y++) for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) {
        const int st = (int)be(2) & 0xFFFF, i = (y * 16 + z) * 16 + x;

        place.sky[i] = (uint8_t)be(1); place.blk[i] = (uint8_t)be(1);
        if (mc188_world_get_block(world, x, 64 + y, z) != st && !mc188_world_set_block(world, x, 64 + y, z, st, &err)) { fprintf(stderr, "no block %d\n", st); exit(2); }
    }
    place.light = (R188SceneLight){.y0 = 64, .nx = 16, .ny = 16, .nz = 16, .sky = place.sky, .blk = place.blk, .biome = biome};
    place.view = (R188View){.world = world, .scene = &place.light};
    for (int k = 0; k < 3; k++) place.cam[k] = bed();
    for (int k = 0; k < 3; k++) place.feet[k] = bed();
    for (int k = 0; k < 3; k++) place.was[k] = bed();
    place.yaw = bef(); place.pitch = bef();
    place.flags = (int)be(4);
    place.eyes = bef(); place.width = bef(); place.height = bef();
    free(place.name);
    place.name = bes();
    place.most = bef();
    memset(place.around, 0, sizeof(place.around));
    if ((place.flags & 8) != 0) {
        Mc188EntityState *h = &place.around[0].s;

        h->id = 7777777;
        h->kind = (place.flags & 16) != 0 ? MC188_ENTITY_OBJECT : MC188_ENTITY_MOB;
        h->type = (place.flags & 16) != 0 ? 77 : 90;
        h->x = bed(); h->y = bed(); h->z = bed(); h->prev_x = bed(); h->prev_y = bed(); h->prev_z = bed();
        h->yaw = bef(); h->pitch = bef(); h->prev_yaw = bef(); h->prev_pitch = bef(); h->eye_height = bef();
    }
    place.on = true;
}

/* the whole of RenderManager.renderEntityStatic */
static void whole(R188Mesher *r, R1Batch *b, R1Ent *e, float partial, int64_t time, Want *w, int n, const char *label)
{
    R1Scene sc = {.view = &place.view, .partial = partial, .eye = 1.62, .view_yaw = place.yaw, .view_pitch = place.pitch, .all = place.around, .count = 2, .time = time, .pointed = (place.flags & 32) != 0 ? e->s.id : -1,
        .no_gui = (place.flags & 64) != 0, .spectator = (place.flags & 128) != 0};
    char name[80];

    memcpy(sc.cam, place.cam, sizeof(sc.cam));
    memcpy(sc.feet, place.feet, sizeof(sc.feet));
    memcpy(sc.was, place.was, sizeof(sc.was));
    e->s.burning = (place.flags & 1) != 0;
    e->s.invisible = (place.flags & 2) != 0;
    e->s.eye_height = place.eyes;
    e->s.width = place.width; e->s.height = place.height;
    e->s.leash_id = (place.flags & 8) != 0 ? place.around[0].s.id : -1;
    e->s.max_health = place.most;
    snprintf(e->name, sizeof(e->name), "%s", place.name);
    if (strlen(e->name) > 3U && strcmp(e->name + strlen(e->name) - 3, "\xC2\xA7r") == 0) e->name[strlen(e->name) - 3] = '\0';        /* what the client gets is the plain name */
    e->tag = (place.flags & 4) == 0 ? R1T_NEVER : e->s.kind == MC188_ENTITY_PLAYER ? R1T_LIVING : e->s.kind == MC188_ENTITY_MOB ? R1T_POINTED : R1T_ALWAYS;
    e->mate = (place.flags & 256) != 0;
    e->flip = r1e_hangs(place.name);
    if (e->bed != 0) {
        const int st = mc188_world_get_block(place.view.world, 4, 70, 4);

        e->bed = r1_id(st) == 26 ? 1 + (st & 3) : e->health <= 0.0f ? 0 : -1;
    }
    snprintf(name, sizeof(name), "%.60s in the world", label);
    r1e_entity(b, &sc, e);
    lights = true;
    compare(r->m, b, w, n, name);
    lights = false;
    place.on = false;
}

static void entity(R188Mesher *r, R1Batch *b, const char *only)
{
    static const R1Mob player = {0, "player", "player", "entity/steve", 0.5f, 1.0f}, stand = {78, "armor_stand", "stand", "entity/armorstand/wood", 0.0f, 1.0f};
    R188View view = {0};
    R1Scene sc = {.view = &view};
    R1Ent *e = calloc(1, sizeof(*e));
    char *label = bes(), *skin = bes(), *cape = bes(), *called = bes();
    const R1Mob *mob = NULL;
    int state;
    Want *w;
    int n;
    double t;
    float bright;

    for (int k = 0; k < 4; k++) e->pose.before[k] = bed();
    for (int k = 0; k < 4; k++) e->pose.now[k] = bed();
    for (int k = 0; k < 2; k++) e->pose.ticks[k] = (int)be(4);
    e->posed = true;
    for (int k = 0; k < 2; k++) e->walked[k] = bef();
    for (int k = 0; k < 2; k++) e->bob[k] = bef();
    e->s.max_health = bef();
    e->spirit = bef();
    sc.time = be(8);
    state = (int)be(1);
    e->marked = (state & 1) != 0;
    e->mark.id = (int)be(4);
    e->mark.x = bed(); e->mark.y = bed(); e->mark.z = bed(); e->mark.prev_x = bed(); e->mark.prev_y = bed(); e->mark.prev_z = bed();
    e->mark.height = bef(); e->mark.eye_height = bef(); e->mark.ticks_existed = (int)be(4);
    place.around[1].s = (Mc188EntityState){.id = (state & 2) != 0 ? 8888888 : -5, .kind = (state & 4) != 0 ? MC188_ENTITY_MOB : MC188_ENTITY_OBJECT, .type = 90, .max_health = (state & 4) != 0 ? 10.0f : 0.0f};
    place.around[1].s.prev_body_yaw = bef(); place.around[1].s.body_yaw = bef();
    for (int i = 0; i < MC188_DRAGON_TRAIL; i++) for (int k = 0; k < 2; k++) e->trail[i][k] = bed();
    snprintf(e->skin, sizeof(e->skin), "%s", skin);
    snprintf(e->cape, sizeof(e->cape), "%s", cape);
    snprintf(e->name, sizeof(e->name), "%s", called);
    e->watcher = (state & 8) != 0;
    e->ears = (state & 16) != 0;
    e->s.id = (int)be(4);
    e->s.kind = (Mc188EntityKind)(int[]){MC188_ENTITY_PLAYER, MC188_ENTITY_MOB, MC188_ENTITY_OBJECT}[be(4)];
    e->s.type = (int)be(4);
    e->s.x = bed(); e->s.y = bed(); e->s.z = bed(); e->s.prev_x = bed(); e->s.prev_y = bed(); e->s.prev_z = bed();
    e->s.yaw = bef(); e->s.pitch = bef(); e->s.prev_yaw = bef(); e->s.prev_pitch = bef(); e->s.head_yaw = bef(); e->s.prev_head_yaw = bef();
    e->s.body_yaw = bef(); e->s.prev_body_yaw = bef(); e->s.limb_swing = bef(); e->s.limb_swing_amount = bef(); e->s.prev_limb_swing_amount = bef();
    e->s.swing_progress = bef(); e->s.prev_swing_progress = bef(); e->s.width = bef(); e->s.height = bef(); sc.partial = bef();
    e->s.sneaking = be(1) != 0; n = (int)be(1); e->s.using_item = n > 0; e->slim = be(1) != 0;
    e->s.ticks_existed = (int)be(4); e->s.hurt_time = (int)be(4); e->s.death_time = (int)be(4);
    e->bed = (int)be(4); e->health = bef();
    e->s.vehicle_id = (state & 2) != 0 ? 8888888 : -1;
    e->s.rider_id = (state & 32) != 0 ? 9999999 : -1;
    e->has = (uint32_t)be(4);
    for (int i = 0; i < 24; i++) e->meta[i] = (int)be(4);
    for (int i = 0; i < 6; i++) for (int k = 0; k < 3; k++) e->rot[i][k] = bef();
    for (int i = 0; i < 5; i++) e->gear[i] = bestack();
    bright = bef();
    sc.all = place.around;
    sc.count = 2;
    w = bequads(&n);
    begin(r, b);
    e->s.on_ground = true;
    sc.cam[0] = sc.was[0] = 0.5; sc.cam[1] = sc.was[1] = 70.0; sc.cam[2] = sc.was[2] = 0.5; sc.eye = 1.62;
    e->s.eye_height = e->s.height * 0.5f;        /* of a guardian */
    if (e->s.kind == MC188_ENTITY_PLAYER) mob = &player;
    else if (e->s.kind == MC188_ENTITY_OBJECT) mob = &stand;
    else for (size_t i = 0; i < sizeof(R1_MOBS) / sizeof(R1_MOBS[0]); i++) if (R1_MOBS[i].type == e->s.type) mob = &R1_MOBS[i];
    t = (double)sc.partial;
    if (place.on) {
        if (only == NULL || strstr(label, only) != NULL || strcmp(only, "in the world") == 0) whole(r, b, e, sc.partial, sc.time, w, n, label);
        place.on = false;
    } else if (mob != NULL && (only == NULL || strstr(label, only) != NULL)) {
        const double at[3] = {e->s.prev_x + (e->s.x - e->s.prev_x) * t, e->s.prev_y + (e->s.y - e->s.prev_y) * t, e->s.prev_z + (e->s.z - e->s.prev_z) * t};

        sc.bright = bright;
        r1e_living(b, &sc, e, mob, at[0], at[1], at[2]);
        if (mob->type == 68) r1e_beam(b, &sc, e, at[0], at[1], at[2]);
        if (mob->type == 63 && e->marked) r1e_recharge(b, &sc, e, at[0], at[1], at[2]);
        compare(r->m, b, w, n, label);
    }
    free(w);
    free(e);
    free(label); free(skin); free(cape); free(called);
}

static void hand(R188Mesher *r, R1Batch *b, const char *only)
{
    R1Hand h = {0};
    char *label = bes();
    float t;
    int n;
    Want *w;

    h.item = bestack();
    h.prev_equip = bef(); h.equip = bef(); h.swing = bef(); h.yaw = bef(); h.pitch = bef(); h.arm_yaw = bef(); h.arm_pitch = bef(); t = bef();
    h.use_count = (int)be(4);
    h.use_max = (int)be(4);
    h.sky = 15;
    w = bequads(&n);
    /* the local player of the oracle has the skin of its UUID */
    for (int i = 0; i < n; i++) if (w[i].texture >= 1000 && strstr(texture[w[i].texture - 1000], "alex") != NULL) { h.slim = true; snprintf(h.skin, sizeof(h.skin), "entity/alex"); }
    r1b_reset(b, r->m);
    b->ms = 12345.0;
    if (only == NULL || strstr(label, only) != NULL) { r1_hand(b, &h, t); compare(r->m, b, w, n, label); }
    free(w);
    free(label);
}

static void object(R188Mesher *r, R1Batch *b, const char *only)
{
    R188SceneLight forest = {.biome = 4};
    R188View view = {.scene = &forest};
    R1Scene sc = {.view = &view};
    R1Ent *e = calloc(1, sizeof(*e));
    char *label = bes(), *title;
    Want *w;
    double t;
    int n;

    e->s.type = (int)be(4);
    e->s.kind = e->s.type == -1 ? MC188_ENTITY_XP_ORB : e->s.type == -2 ? MC188_ENTITY_PAINTING : MC188_ENTITY_OBJECT;
    e->s.id = (int)be(4);
    e->s.x = bed(); e->s.y = bed(); e->s.z = bed(); e->s.prev_x = bed(); e->s.prev_y = bed(); e->s.prev_z = bed();
    e->s.yaw = bef(); e->s.pitch = bef(); e->s.prev_yaw = bef(); e->s.prev_pitch = bef(); sc.partial = bef(); sc.view_yaw = bef(); sc.view_pitch = bef();
    e->s.data = (int)be(4); e->s.ticks_existed = (int)be(4); e->age = (int)be(4);
    title = bes();
    e->s.title = title;
    e->has = (uint32_t)be(4);
    for (int i = 0; i < 24; i++) e->meta[i] = (int)be(4);
    e->knock = bef();
    e->s.fuse = (int)be(4);
    for (int i = 0; i < 5; i++) e->gear[i].id = -1;
    e->gear[0] = bestack();
    sc.bright = bef();
    e->s.vehicle_id = e->s.rider_id = -1;
    w = bequads(&n);
    begin(r, b);
    t = (double)sc.partial;
    if (place.on) {
        if (only == NULL || strstr(label, only) != NULL || strcmp(only, "in the world") == 0) whole(r, b, e, sc.partial, sc.time, w, n, label);
        place.on = false;
    } else if (only == NULL || strstr(label, only) != NULL) {
        (void)r1e_object(b, &sc, e, e->s.prev_x + (e->s.x - e->s.prev_x) * t, e->s.prev_y + (e->s.y - e->s.prev_y) * t, e->s.prev_z + (e->s.z - e->s.prev_z) * t);
        compare(r->m, b, w, n, label);
    }
    free(w);
    free(e);
    free(title);
    free(label);
}

static void tile(R188Mesher *r, R1Batch *b, const char *only)
{
    char *label = bes();
    int kind = (int)be(4), id = (int)be(4), meta = (int)be(4), extra = (int)be(4), n;
    float lid = bef();
    Want *w = bequads(&n);

    begin(r, b);
    r1m_translate(&b->m, 1.5, -0.5, 2.25);
    if (kind == 0) r1e_chest(b, id, meta, extra != 0, lid);
    else if (kind == 1) r1e_sign(b, id == 63, meta, NULL, -1);
    else r1e_skull(b, meta, (float)((extra >> 4) * 360) / 16.0f, extra & 15, NULL);
    if (only == NULL || strstr(label, only) != NULL) compare(r->m, b, w, n, label);
    free(w);
    free(label);
}

static void moving(R188Mesher *r, R1Batch *b, const char *only)
{
    char *label = bes();
    Mc188MovingBlock k = {0};
    static R188Cache c;
    double rel[3];
    float partial;
    Want *w;
    int n, what;

    k.x = (int)be(4); k.y = (int)be(4); k.z = (int)be(4); k.state = (int)be(4); k.side = (int)be(4); k.extending = be(4) != 0; what = (int)be(4); k.head = what == 1;
    k.prev_progress = bef(); k.progress = bef(); partial = bef();
    for (int a = 0; a < 3; a++) rel[a] = bed();
    c.x0 = k.x - 8; c.y0 = k.y - 8; c.z0 = k.z - 8;
    c.live = true;
    c.top = 15;
    for (int y = 5; y <= 11; y++) for (int z = 5; z <= 11; z++) for (int x = 5; x <= 11; x++) {
        int i = RI(x, y, z);

        c.st[i] = (uint16_t)be(2); c.sky[i] = (uint8_t)be(1); c.blk[i] = (uint8_t)be(1);
        c.mixed[i] = -1;
    }
    for (int z = 5; z <= 11; z++) for (int x = 5; x <= 11; x++) c.biome[(z + R1M) * R1N + x + R1M] = (uint8_t)be(1);
    w = bequads(&n);
    begin(r, b);
    if (what == 2) { const int at[3] = {k.x, k.y, k.z}; r1_falling_block(b, r, &c, k.state, at, rel[0], rel[1], rel[2]); }
    else r1_moving_block(b, r, &c, &k, partial, rel);
    if (only == NULL || strstr(label, only) != NULL) compare(r->m, b, w, n, label);
    free(w);
    free(label);
}

static void skip(int what)
{
    if (what == 6) {
        in += 1 + 4096 * 4 + 72 + 8;
        { const int flags = (int)be(4); in += 12; free(bes()); in += 4; if ((flags & 8) != 0) in += 48 + 20; }
        return;
    }
    free(bes());
    if (what == 3) { in += 8 + 48 + 28 + 12; free(bes()); in += 4 + 96 + 8 + 17 + 4; }
    else if (what == 1) { for (int i = 0; i < 3; i++) free(bes()); in += 72 + 16 + 8 + 8 + 1 + 64 + 8 + 512 + 12 + 48 + 64 + 3 + 20 + 4 + 96 + 72 + 5 * 17 + 4; }
    else in += what == 4 ? 20 : what == 5 ? 28 + 12 + 24 + 343 * 4 + 49 : 17 + 32 + 8;
    { int n = (int)be(4); in += (size_t)n * (2U + 16U + 16U + 4U * 44U); }
}

int main(int argc, char **argv)
{
    size_t size = 0, zipped = 0;
    uint8_t *data = argc > 3 ? (uint8_t *)read_file(argv[3], &size) : NULL;
    char *zip = argc > 3 ? read_file(argv[2], &zipped) : NULL;
    const char *only = argc > 4 && argv[4][0] != '\0' ? argv[4] : NULL;
    static R188Extra extra;
    R188Mesher *r;
    R1Batch b = {0};
    int what;

    if (data == NULL || zip == NULL) { fprintf(stderr, "usage: %s ASSETS CLIENT.JAR ORACLE.bin [LABEL [VERBOSE]]\n", argv[0]); return 2; }
    verbose = argc > 5 ? atoi(argv[5]) : 1;
    r = r188_mesher_create(argv[1]);
    if (r == NULL) return 2;
    extra.zip = (McBytes){(const unsigned char *)zip, zipped};
    extra.index = hf_zip_index(extra.zip);
    r->m->extra = r188_extra_read;
    r->m->extra_ctx = &extra;
    for (int pass = 0; pass < 2; pass++) {       /* the names are at the end */
        in = data;
        in_end = data + size;
        if (be(4) != 0x46313838) { fprintf(stderr, "not a frame oracle\n"); return 2; }
        while ((what = (int)be(4)) != 0) {
            if (pass == 0) skip(what);
            else if (what == 1) entity(r, &b, only);
            else if (what == 2) hand(r, &b, only);
            else if (what == 3) object(r, &b, only);
            else if (what == 5) moving(r, &b, only);
            else if (what == 6) stand_in();
            else tile(r, &b, only);
        }
        if (pass == 1) break;
        nsprite = (int)be(4);
        sprite = calloc((size_t)nsprite + 1U, sizeof(*sprite));
        for (int i = 0; i < nsprite; i++) sprite[i] = bes();
        ntexture = (int)be(4);
        texture = calloc((size_t)ntexture + 1U, sizeof(*texture));
        for (int i = 0; i < ntexture; i++) texture[i] = bes();
    }
    for (int i = 0; i < ntally; i++) if (tally[i].bad > 0 || verbose > 0) printf("%-34s %4ld cases %4ld differ %7ld quads %6ld differ %6ld extra\n", tally[i].name, tally[i].cases, tally[i].bad, tally[i].want, tally[i].missing, tally[i].extra);
    printf("1.8.8 frame oracle: %ld quads compared, %ld cases differ\n", checks, failures);
    return failures > 0;
}
