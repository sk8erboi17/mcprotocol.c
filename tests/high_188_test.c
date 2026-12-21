/* 1.8.8 in render.m without any asset: the states that neighbours decide (Block.getActualState), the light of
 * the offline scene, and the packets that the renderer keeps for itself (chat, tab list, scoreboard, titles,
 * signs). With assets188/ next to it the scene is meshed as well: every model must be found.
 * The comparison with the vanilla classes is in high_188_oracle_test and high_188_frame_test. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high 1.8.8 (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) { fprintf(stderr, "FAIL high 1.8.8: %s\n", what); failures++; }
}

static void check_text(const char *got, const char *want, const char *what)
{
    if (strcmp(got, want) != 0) { fprintf(stderr, "FAIL high 1.8.8: %s: got \"%s\" want \"%s\"\n", what, got, want); failures++; }
}

/* ---- neighbours ---- */

static void property(R188Scene *s, int x, int y, int z, const char *key, const char *want)
{
    R188View v = {.world = s->world, .scene = &s->light};
    int empty = 0, id = r1_id(mc188_world_get_block(s->world, x, y, z));
    R188Cache *c = r188_snapshot(&v, x >> 4, y >> 4, z >> 4, &empty);
    char what[120];

    snprintf(what, sizeof(what), "%s at %d %d %d: %s", R188_BLOCKS[id].name, x, y, z, key);
    if (c == NULL) { check(false, what); return; }
    check_text(r1_get(id, r1_actual(c, x & 15, y & 15, z & 15), key), want, what);
    free(c);
}

static void test_neighbours(void)
{
    R188Scene s = {0};
    McError err;

    s.world = mc188_world_create(&err);
    check(s.world != NULL, "a world");
    if (s.world == NULL) return;
    for (int cz = -1; cz < 2; cz++) for (int cx = -1; cx < 2; cx++) (void)mc188_world_set_chunk_loaded(s.world, cx, cz, true, &err);
    r1_fill(&s, 0, 60, 0, 15, 60, 15, 1, 0);
    r1_put(&s, 2, 61, 2, 85, 0); r1_put(&s, 3, 61, 2, 85, 0); r1_put(&s, 2, 61, 3, 1, 0); r1_put(&s, 2, 61, 1, 113, 0);
    property(&s, 2, 61, 2, "east", "true");
    property(&s, 2, 61, 2, "south", "true");
    property(&s, 2, 61, 2, "north", "false");        /* a nether fence is of another material */
    property(&s, 2, 61, 2, "west", "false");
    r1_put(&s, 15, 61, 2, 102, 0); r1_put(&s, 16, 61, 2, 102, 0);
    property(&s, 15, 61, 2, "east", "true");         /* over the edge of the section */
    property(&s, 16, 61, 2, "west", "true");
    r1_put(&s, 6, 61, 6, 53, 0); r1_put(&s, 7, 61, 6, 53, 2);
    property(&s, 6, 61, 6, "shape", "outer_right");
    r1_put(&s, 6, 61, 9, 53, 0);
    property(&s, 6, 61, 9, "shape", "straight");
    r1_put(&s, 9, 61, 9, 64, 0); r1_put(&s, 9, 62, 9, 64, 9);
    property(&s, 9, 61, 9, "hinge", "right");
    property(&s, 9, 62, 9, "facing", "east");
    r1_put(&s, 12, 61, 12, 55, 15); r1_put(&s, 13, 61, 12, 1, 0); r1_put(&s, 13, 62, 12, 55, 14); r1_put(&s, 11, 61, 12, 55, 14);
    property(&s, 12, 61, 12, "east", "up");
    property(&s, 12, 61, 12, "west", "side");
    property(&s, 12, 61, 12, "north", "none");
    r1_put(&s, 4, 61, 12, 2, 0); r1_put(&s, 4, 62, 12, 78, 0);
    property(&s, 4, 61, 12, "snowy", "true");
    r1_put(&s, 12, 64, 4, 50, 5);
    r1_scene_light(&s, 0, 56, 0, 16, 16, 16);
    {
        R188View v = {.world = s.world, .scene = &s.light};

        check(r188_light(&v, 12, 64, 4, false) == 14, "a torch gives 14");
        check(r188_light(&v, 9, 64, 4, false) == 11, "and one less for every block");
        check(r188_light(&v, 8, 61, 1, true) == 15, "sky light on the floor");
        check(r188_light(&v, 8, 59, 8, true) < 15, "less under it");
    }
    r188_scene_destroy(&s);
}

/* ---- packets ----
 * IChatComponent.getFormattedText closes every part with the reset code. */

static uint8_t buf[2048];
static size_t len;

static void b1(int v) { buf[len++] = (uint8_t)v; }
static void b4(uint32_t v) { for (int k = 24; k >= 0; k -= 8) b1((int)(v >> k & 255U)); }
static void str(const char *s) { size_t n = strlen(s); b1((int)n); memcpy(buf + len, s, n); len += n; }       /* under 128 bytes */
static void at(int x, int y, int z)
{
    uint64_t p = ((uint64_t)x & 0x3FFFFFFU) << 38 | ((uint64_t)y & 0xFFFU) << 26 | ((uint64_t)z & 0x3FFFFFFU);

    b4((uint32_t)(p >> 32)); b4((uint32_t)p);
}
static void uuid(int n) { for (int i = 0; i < 16; i++) b1(i == 15 ? n : 0); }

/* every prefix as well: a short packet must not read past its end */
static void send(R1Client *c, R1Client *spare, int id)
{
    for (size_t n = 0; n < len; n++) {
        uint8_t *cut = malloc(n + 1U);

        if (cut == NULL) break;
        memcpy(cut, buf, n);
        r1c_packet(spare, NULL, id, cut, n);
        free(cut);
    }
    r1c_packet(c, NULL, id, buf, len);
    len = 0;
}

static void test_packets(R188Mesher *r)
{
    R1Client *c = calloc(1, sizeof(*c)), *spare = calloc(1, sizeof(*spare));
    const R1Tab *t;
    char name[200];

    if (c == NULL || spare == NULL) { free(c); free(spare); return; }
    r1c_init(c, r);
    r1c_init(spare, r);
    b4(7); b1(0); b1(0); b1(1); b1(20); str("flat"); b1(0); send(c, spare, 0x01);
    check(c->id == 7 && c->flat_world, "S01: the id and the kind of world");

    str("{\"text\":\"\",\"extra\":[{\"text\":\"Hi\",\"color\":\"red\"},\" you\"]}"); b1(0); send(c, spare, 0x02);
    check(c->nchat == 1, "S02: one line of chat");
    check(strstr(c->chat[0].text, "Hi") != NULL && strstr(c->chat[0].text, " you") != NULL && strstr(c->chat[0].text, "\xC2\xA7" "c") != NULL, "S02: the text and its colour");
    str("{\"text\":\"bar\"}"); b1(2); send(c, spare, 0x02);
    check_text(c->action, "bar\xC2\xA7" "r", "S02: the action bar");
    check(c->nchat == 1, "S02: which is not chat");

    b1(0); b1(2);
    uuid(2); str("Alice"); b1(1); str("textures"); str("e30="); b1(0); b1(0); b1(50); b1(0);
    uuid(3); str("Bob"); b1(0); b1(1); b1(90); b1(1); str("{\"text\":\"Bobby\"}");
    send(c, spare, 0x38);
    check(c->ntab == 2, "S38: two players");
    t = r1c_tab_by_name(c, "Alice");
    check(t != NULL && t->ping == 50 && t->mode == 0 && t->textures != NULL && strcmp(t->textures, "e30=") == 0 && !t->slim, "S38: Alice");
    t = r1c_tab_by_name(c, "Bob");
    check(t != NULL && t->mode == 1 && strcmp(t->display, "Bobby\xC2\xA7" "r") == 0 && t->slim, "S38: Bob");
    b1(2); b1(1); uuid(2); b1(120); send(c, spare, 0x38);
    t = r1c_tab_by_name(c, "Alice");
    check(t != NULL && t->ping == 120, "S38: the ping");
    b1(4); b1(1); uuid(2); send(c, spare, 0x38);
    check(c->ntab == 1 && r1c_tab_by_name(c, "Alice") == NULL && r1c_tab_by_name(c, "Bob") != NULL, "S38: a player leaves");

    str("red"); b1(0); str("Red"); str("\xC2\xA7" "c[R] "); str(" *"); b1(0); str("always"); b1(12); b1(1); str("Bob"); send(c, spare, 0x3E);
    r1c_team_name(c, "Bob", name, sizeof(name));
    check_text(name, "\xC2\xA7" "c[R] Bob *", "S3E: prefix and suffix");
    str("red"); b1(4); b1(1); str("Bob"); send(c, spare, 0x3E);
    r1c_team_name(c, "Bob", name, sizeof(name));
    check_text(name, "Bob", "S3E: out of the team");

    str("k"); b1(0); str("Kills"); str("integer"); send(c, spare, 0x3B);
    str("Bob"); b1(0); str("k"); b1(5); send(c, spare, 0x3C);
    str("Eve"); b1(0); str("k"); b1(9); send(c, spare, 0x3C);
    b1(1); str("k"); send(c, spare, 0x3D);
    check(c->nobjective == 1 && c->nscore == 2 && r1c_objective(c, 1) == 0, "S3B, S3C, S3D: a sidebar");
    str("Bob"); b1(0); str("k"); b1(6); send(c, spare, 0x3C);
    check(c->nscore == 2, "S3C: a new value takes the place of the old one");
    str("Eve"); b1(1); str(""); send(c, spare, 0x3C);
    check(c->nscore == 1 && c->score[0].value == 6, "S3C: a name leaves all objectives");
    str("k"); b1(1); send(c, spare, 0x3B);
    check(c->nobjective == 0 && c->nscore == 0 && r1c_objective(c, 1) < 0, "S3B: the objective goes with its scores");

    b1(2); b4(5); b4(40); b4(6); send(c, spare, 0x45);
    b1(1); str("{\"text\":\"under\"}"); send(c, spare, 0x45);
    b1(0); str("{\"text\":\"Big\"}"); send(c, spare, 0x45);
    check_text(c->title, "Big\xC2\xA7" "r", "S45: the title");
    check_text(c->subtitle, "under\xC2\xA7" "r", "S45: the subtitle");
    check(c->title_ticks == 51, "S45: and its time");
    b1(3); send(c, spare, 0x45);
    check(c->title[0] == '\0' && c->title_ticks == 0, "S45: cleared");

    at(-5, 64, 30000); str("{\"text\":\"one\"}"); str("\"two\""); str("\"\""); str("{\"text\":\"four\",\"color\":\"blue\"}"); send(c, spare, 0x33);
    check(c->nsign == 1 && c->sign[0].x == -5 && c->sign[0].y == 64 && c->sign[0].z == 30000, "S33: the place of a sign");
    if (c->nsign == 1) { check_text(c->sign[0].text[0], "one\xC2\xA7" "r", "S33: line 1"); check_text(c->sign[0].text[1], "two\xC2\xA7" "r", "S33: line 2"); check_text(c->sign[0].text[2], "", "S33: line 3"); }
    at(-5, 64, 30000); send(c, spare, 0x36);
    at(-5, 64, 30000); for (int i = 0; i < 4; i++) str("\"late\""); send(c, spare, 0x33);
    if (c->nsign == 1) check_text(c->sign[0].text[0], "one\xC2\xA7" "r", "S33: not the sign that S36 gave to the editor");
    c->sign_open = false;
    r1_chat_to(r->m, "{\"text\":\"a\",\"color\":\"red\",\"extra\":[\"b\"]}", 40, name, sizeof(name), true);
    check_text(name, "ab", "getUnformattedText");
    {
        R1Screen s = {.kind = MC188_SCREEN_SIGN, .mx = 213.0f, .my = 185.0f};

        check(r1s_at(&s, 427, 240) == 0, "GuiEditSign: the Done button");
        s.my = 170.0f;
        check(r1s_at(&s, 427, 240) == -1, "GuiEditSign: above it");
    }

    str("{\"text\":\"top\"}"); str("{\"text\":\"bottom\"}"); send(c, spare, 0x47);
    check(strcmp(c->header, "top\xC2\xA7" "r") == 0 && strcmp(c->footer, "bottom\xC2\xA7" "r") == 0, "S47: header and footer");
    r1c_free(c);
    r1c_free(spare);
    free(c);
    free(spare);
}

/* ---- the scene, with the assets ---- */

static void test_models(R188Mesher *r)
{
    int missing = 0, models = 0;

    for (int id = 1; id < 256; id++) {
        if (R188_BLOCKS[id].name == NULL || R188_BLOCKS[id].render != 3) continue;
        for (int meta = 0; meta < 16; meta++) {
            const R188Baked *b = R188_BLOCKS[id].meta[meta] < 0 ? NULL : r188_baked(r, id, R188_BLOCKS[id].meta[meta]);

            if (R188_BLOCKS[id].meta[meta] < 0) continue;
            models++;
            if (b == NULL || b->nalt == 0) { fprintf(stderr, "FAIL high 1.8.8: no model for %s:%d\n", R188_BLOCKS[id].name, meta); missing++; }
        }
    }
    failures += missing;
    printf("high 1.8.8: %d block models\n", models);
}

int main(void)
{
    const char *root = getenv("HIGH_ASSETS188");
    R188Mesher *r = r188_mesher_create(root != NULL ? root : "assets188/assets");
    const Sprite *sp;

    if (r == NULL) { fprintf(stderr, "FAIL high 1.8.8: no mesher\n"); return 1; }
    test_neighbours();
    test_packets(r);
    sp = get_sprite(r->m, "blocks/stone");
    if (sp != NULL && !sp->missing) test_models(r);
    else puts("high 1.8.8: SKIP the models (no assets188)");
    r188_mesher_destroy(r);
    if (failures == 0) puts("PASS high 1.8.8");
    return failures == 0 ? 0 : 1;
}

#endif
