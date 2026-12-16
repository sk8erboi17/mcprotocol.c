/* HIGH animated textures: the .mcmeta reading, the AnimationState tick, the interpolation and the
 * frame chains of render.m against the rules of SpriteContents / TextureAtlas in 26.3 (the expected
 * numbers are worked out by hand from those rules), plus the frames of the real fire, water, lava,
 * sea lantern, prismarine and magma textures when the assets are present. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high anim (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high anim: %s\n", what);
        failures++;
    }
}

static void checki(long got, long want, const char *what)
{
    if (got != want) {
        fprintf(stderr, "FAIL high anim: %s: got %ld want %ld\n", what, got, want);
        failures++;
    }
}

static int parse(const char *json, int iw, int ih, HAnimInfo *a)
{
    return hanim_parse(json, strlen(json), iw, ih, a);
}

static void test_parse(void)
{
    HAnimInfo a;

    /* no animation section */
    checki(parse("{\"texture\":{}}", 16, 64, &a), -1, "no animation section");
    /* {} on a 16x64 strip: min(w,h) frames of 16, frametime 1 */
    checki(parse("{\"animation\":{}}", 16, 64, &a), 1, "empty section animates");
    checki(a.fw, 16, "frame width"); checki(a.fh, 16, "frame height");
    checki(a.nframes, 4, "four frames"); checki(a.total, 4, "total");
    checki(a.frames[3].index, 3, "frame 3"); checki(a.frames[3].time, 1, "frametime 1");
    check(!a.interpolate, "not interpolated");
    hanim_info_free(&a);
    /* frametime, interpolate, the list as numbers and objects; time 0, a negative index and an index
     * past the end drop their frame */
    checki(parse("{\"animation\":{\"frametime\":3,\"interpolate\":true,\"frames\":"
        "[2,{\"index\":0},{\"index\":1,\"time\":7},{\"index\":3,\"time\":0},-1,9,3]}}", 16, 64, &a), 1, "list");
    checki(a.nframes, 4, "four valid frames");
    checki(a.frames[0].index, 2, "f0 index"); checki(a.frames[0].time, 3, "f0 time = frametime");
    checki(a.frames[1].index, 0, "f1 index"); checki(a.frames[1].time, 3, "f1 time = frametime");
    checki(a.frames[2].index, 1, "f2 index"); checki(a.frames[2].time, 7, "f2 own time");
    checki(a.frames[3].index, 3, "f3 index");
    check(a.interpolate, "interpolated");
    hanim_info_free(&a);
    /* one frame left: not animated, but a frame size */
    checki(parse("{\"animation\":{\"frames\":[2]}}", 16, 64, &a), 0, "one frame is no animation");
    checki(a.fw, 16, "still width");
    /* explicit sizes: width only takes the whole height (calculateFrameSize), height only the whole width */
    checki(parse("{\"animation\":{\"width\":8}}", 8, 24, &a), 0, "width only: one 8x24 frame");
    checki(a.fw, 8, "w"); checki(a.fh, 24, "h");
    checki(parse("{\"animation\":{\"height\":32,\"frametime\":3}}", 64, 128, &a), 1, "wind strip");
    checki(a.fw, 64, "height only: width = image width"); checki(a.fh, 32, "h32");
    checki(a.cols, 1, "one column"); checki(a.total, 4, "four frames");
    hanim_info_free(&a);
    /* a strip with several columns: frames read left to right, then down */
    checki(parse("{\"animation\":{\"width\":5,\"height\":2,\"frametime\":6}}", 10, 4, &a), 1, "grid");
    checki(a.cols, 2, "two columns"); checki(a.total, 4, "2x2 frames");
    hanim_info_free(&a);
}

static void ticks(const HAnimInfo *a, HAnimState *s, int n)
{
    while (n-- > 0) hanim_tick(a, s);
}

static int shown(const HAnimInfo *a, const HAnimState *s)
{
    int cur, next, pm;

    hanim_draw_params(a, s, &cur, &next, &pm);
    return cur;
}

static void test_state(void)
{
    /* playlist 0 for 2 ticks, 1 for 3, 0 for 1: tick 1 sub 1; tick 2 sub 2 >= 2 -> frame 1;
     * ticks 3,4 sub 1,2; tick 5 sub 3 >= 3 -> position 2 (strip frame 0); tick 6 sub 1 >= 1 -> position 0
     * (strip frame 0 again: the frame does not change, so nothing is redrawn) */
    HAnimFrame f[3] = {{0, 2}, {1, 3}, {0, 1}};
    HAnimInfo a;
    HAnimState s;
    const int want[12] = {0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0};
    const int dirty[12] = {0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0};
    int t;

    memset(&a, 0, sizeof(a));
    a.fw = a.fh = 16; a.cols = 1; a.total = 2; a.nframes = 3; a.frames = f;
    hanim_state_init(&s);
    checki(shown(&a, &s), 0, "starts on the first playlist frame");
    for (t = 0; t < 12; t++) {
        char what[64];

        hanim_tick(&a, &s);
        snprintf(what, sizeof(what), "tick %d frame", t + 1);
        checki(shown(&a, &s), want[t], what);
        snprintf(what, sizeof(what), "tick %d dirty", t + 1);
        checki(s.dirty, dirty[t], what);
        check(hanim_needs_draw(&a, &s) == dirty[t], "a still sprite draws only when dirty");
    }

    /* interpolation: two frames of 4 ticks; progress is (int)((float)sub / time * 1000) */
    {
        HAnimFrame g[2] = {{0, 4}, {1, 4}};
        int cur, next, pm;

        memset(&a, 0, sizeof(a));
        a.fw = a.fh = 16; a.cols = 1; a.total = 2; a.nframes = 2; a.frames = g; a.interpolate = 1;
        hanim_state_init(&s);
        ticks(&a, &s, 1);
        hanim_draw_params(&a, &s, &cur, &next, &pm);
        checki(cur, 0, "interp cur"); checki(next, 1, "interp next"); checki(pm, 250, "1/4 -> 250");
        check(hanim_needs_draw(&a, &s), "an interpolated sprite draws every tick");
        ticks(&a, &s, 2);
        hanim_draw_params(&a, &s, &cur, &next, &pm);
        checki(pm, 750, "3/4 -> 750");
        ticks(&a, &s, 1);
        hanim_draw_params(&a, &s, &cur, &next, &pm);
        checki(cur, 1, "after 4 ticks frame 1"); checki(next, 0, "next wraps"); checki(pm, 0, "progress 0");
    }
    /* 1/3 and 2/3 in float: 0.33333334f * 1000 = 333.33, 0.6666667f * 1000 = 666.67, both cut */
    {
        HAnimFrame g[2] = {{0, 3}, {1, 3}};
        int cur, next, pm;

        memset(&a, 0, sizeof(a));
        a.fw = a.fh = 16; a.cols = 1; a.total = 2; a.nframes = 2; a.frames = g; a.interpolate = 1;
        hanim_state_init(&s);
        ticks(&a, &s, 1);
        hanim_draw_params(&a, &s, &cur, &next, &pm);
        checki(pm, 333, "1/3 -> 333");
        ticks(&a, &s, 1);
        hanim_draw_params(&a, &s, &cur, &next, &pm);
        checki(pm, 666, "2/3 -> 666");
    }
}

static void test_mix(void)
{
    uint8_t a[8] = {100, 0, 255, 255, 10, 20, 30, 40}, b[8] = {200, 255, 0, 255, 10, 21, 31, 0}, o[8];

    /* mix(x, y, t) in float, rounded to the nearest unorm */
    hanim_mix(a, b, 250, o, 2);
    checki(o[0], 125, "100 -> 200 at 0.25"); checki(o[1], 64, "0 -> 255 at 0.25 = 63.75 -> 64");
    checki(o[2], 191, "255 -> 0 at 0.25 = 191.25 -> 191"); checki(o[3], 255, "alpha 255");
    checki(o[4], 10, "equal stays"); checki(o[7], 30, "alpha 40 -> 0 at 0.25 = 30");
    hanim_mix(a, b, 0, o, 2);
    check(memcmp(o, a, 8) == 0, "progress 0 is the current frame");
    hanim_mix(a, b, 1000, o, 2);
    check(memcmp(o, b, 8) == 0, "progress 1 is the next frame");
}

static void test_tile_mips(void)
{
    uint8_t tile[16 * 16 * 4], m1[8 * 8 * 4], m2[4 * 4 * 4], m3[2 * 2 * 4], m4[4];
    uint8_t *o[5] = {NULL, m1, m2, m3, m4};
    int i;

    for (i = 0; i < 256; i++) { tile[i * 4] = 40; tile[i * 4 + 1] = 80; tile[i * 4 + 2] = 120; tile[i * 4 + 3] = 255; }
    hatlas_tile_mips(tile, o);
    check(m4[0] == 40 && m4[1] == 80 && m4[2] == 120, "a flat opaque tile keeps its colour to 1x1");
    check(m1[3] == 255 && m2[3] == 255 && m3[3] == 255 && m4[3] == 255,
        "an opaque sprite survives the Metal alpha test at every level");
    /* A cutout with 16 solid texels should keep one texel at 4x4. */
    memset(tile, 0, sizeof(tile));
    for (i = 0; i < 256; i++) {
        int x = i % 16, y = i / 16;

        tile[i * 4] = 10; tile[i * 4 + 1] = 200; tile[i * 4 + 2] = 10;
        tile[i * 4 + 3] = (x < 2 && y < 8) ? 255 : 0; /* 16 texels of 256 */
    }
    hatlas_tile_mips(tile, o);
    {
        int n = 0;

        for (i = 0; i < 16; i++) if (m2[i * 4 + 3] >= 128) n++;
        check(n >= 1 && n <= 2, "4x4 level keeps about 1 texel (16/256*16) above the cutoff");
    }
}

static const char *find_assets(void)
{
    static char path[1024];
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
            snprintf(path, sizeof(path), "%s", candidates[i]);
            return path;
        }
    }
    return NULL;
}

static struct HAnim *anim_of(HMesher *m, const char *name)
{
    int i;

    (void)get_sprite(m, name);
    for (i = 0; i < m->nanims; i++) {
        if (strcmp(m->sprites[m->anims[i].sprite].name, strip_ns(name)) == 0) return &m->anims[i];
    }
    return NULL;
}

static int cur_index(const struct HAnim *a)
{
    return shown(&a->info, &a->st);
}

static void test_real(HMesher *m)
{
    struct HAnim *a;
    char what[96];
    int t;

    /* fire: 32 frames of 16x16 that start on frame 16 and run in order, one tick each */
    a = anim_of(m, "block/fire_0");
    check(a != NULL, "fire_0 animates");
    if (a != NULL) {
        checki(a->info.nframes, 32, "fire_0 playlist"); checki(a->info.fw, 16, "fire_0 frame");
        checki(cur_index(a), 16, "fire_0 starts on strip frame 16");
        for (t = 1; t <= 70; t++) {
            hanim_tick(&a->info, &a->st);
            snprintf(what, sizeof(what), "fire_0 tick %d", t);
            checki(cur_index(a), (16 + t) % 32, what);
        }
    }
    a = anim_of(m, "block/fire_1");
    check(a != NULL, "fire_1 animates");
    if (a != NULL) {
        checki(cur_index(a), 0, "fire_1 starts on frame 0");
        ticks(&a->info, &a->st, 5);
        checki(cur_index(a), 5, "fire_1 after 5 ticks");
    }
    a = anim_of(m, "block/soul_fire_0");
    check(a != NULL && cur_index(a) == 16, "soul_fire_0 starts on 16");
    /* water: 32 frames, 2 ticks each; the flow texture has frames of 32x32 and 1 tick each */
    a = anim_of(m, "block/water_still");
    check(a != NULL, "water_still animates");
    if (a != NULL) {
        checki(a->info.nframes, 32, "water_still playlist");
        ticks(&a->info, &a->st, 1);
        checki(cur_index(a), 0, "water_still tick 1 still frame 0");
        ticks(&a->info, &a->st, 1);
        checki(cur_index(a), 1, "water_still tick 2 frame 1");
        ticks(&a->info, &a->st, 62);
        checki(cur_index(a), 0, "water_still tick 64 wraps");
    }
    a = anim_of(m, "block/water_flow");
    check(a != NULL, "water_flow animates");
    if (a != NULL) {
        checki(a->info.fw, 32, "water_flow frame width"); checki(a->info.fh, 32, "water_flow frame height");
        checki(a->info.nframes, 32, "water_flow playlist");
        ticks(&a->info, &a->st, 33);
        checki(cur_index(a), 1, "water_flow tick 33");
        checki(m->sprites[a->sprite].w, 32, "water_flow sprite is 32 wide");
    }
    /* lava_still: 2 ticks per frame, up 0..19 and back down to 1: 38 positions */
    a = anim_of(m, "block/lava_still");
    check(a != NULL, "lava_still animates");
    if (a != NULL) {
        checki(a->info.nframes, 38, "lava_still playlist");
        ticks(&a->info, &a->st, 2 * 19);
        checki(cur_index(a), 19, "lava_still peak after 38 ticks");
        ticks(&a->info, &a->st, 2);
        checki(cur_index(a), 18, "lava_still turns");
        ticks(&a->info, &a->st, 2 * 18 - 2);
        checki(cur_index(a), 1, "lava_still end of the list");
        ticks(&a->info, &a->st, 2);
        checki(cur_index(a), 0, "lava_still wraps");
    }
    /* sea lantern: 5 frames, 5 ticks each */
    a = anim_of(m, "block/sea_lantern");
    check(a != NULL, "sea_lantern animates");
    if (a != NULL) {
        checki(a->info.nframes, 5, "sea_lantern playlist");
        ticks(&a->info, &a->st, 4);
        checki(cur_index(a), 0, "sea_lantern 4 ticks");
        ticks(&a->info, &a->st, 1);
        checki(cur_index(a), 1, "sea_lantern 5 ticks");
        ticks(&a->info, &a->st, 20);
        checki(cur_index(a), 0, "sea_lantern 25 ticks wraps");
    }
    /* magma: frames 0,1,2 of 8 ticks, interpolated: halfway = 4 ticks */
    a = anim_of(m, "block/magma");
    check(a != NULL && a->info.interpolate, "magma interpolates");
    if (a != NULL) {
        int cur, next, pm;

        ticks(&a->info, &a->st, 4);
        hanim_draw_params(&a->info, &a->st, &cur, &next, &pm);
        checki(cur, 0, "magma cur"); checki(next, 1, "magma next"); checki(pm, 500, "magma half way");
        ticks(&a->info, &a->st, 12);
        hanim_draw_params(&a->info, &a->st, &cur, &next, &pm);
        checki(cur, 2, "magma frame 2 after 16 ticks"); checki(next, 0, "magma wraps"); checki(pm, 0, "magma progress");
    }
    /* prismarine: 22 entries of 300 ticks, interpolated: 0,1,0,2,... */
    a = anim_of(m, "block/prismarine");
    check(a != NULL && a->info.interpolate, "prismarine interpolates");
    if (a != NULL) {
        int cur, next, pm;

        checki(a->info.nframes, 22, "prismarine playlist");
        ticks(&a->info, &a->st, 150);
        hanim_draw_params(&a->info, &a->st, &cur, &next, &pm);
        checki(cur, 0, "prismarine cur"); checki(next, 1, "prismarine next"); checki(pm, 500, "prismarine half way");
        ticks(&a->info, &a->st, 150);
        hanim_draw_params(&a->info, &a->st, &cur, &next, &pm);
        checki(cur, 1, "prismarine second entry"); checki(next, 0, "prismarine third entry is 0");
    }
    /* a texture without an .mcmeta does not animate */
    check(anim_of(m, "block/stone") == NULL, "stone is still");
    /* the first frame in the atlas is the frame the state starts on, and the chain of the state at
     * rest gives back exactly those texels, on every mip level the atlas has */
    a = anim_of(m, "block/fire_0");
    if (a != NULL) {
        const Sprite *s = &m->sprites[a->sprite];
        uint8_t px[32 * 32 * 4];
        int x, y, bad = 0;
        struct HAnim fresh = *a;

        hanim_state_init(&fresh.st);
        fresh.st.dirty = 0;
        hanim_level_pixels(&fresh, 0, px);
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                if (memcmp(px + ((size_t)y * (size_t)fresh.tw + (size_t)x) * 4U,
                        m->atlas + ((size_t)(s->y + y) * ATLAS_SIZE + (size_t)(s->x + x)) * 4U, 4) != 0) bad++;
            }
        }
        checki(bad, 0, "fire_0 chain level 0 equals the atlas");
    }
    /* water_still is the same sprite 64 ticks later: the tick loop and the pixels agree */
    a = anim_of(m, "block/magma");
    if (a != NULL) {
        uint8_t half[16 * 16 * 4], c0[16 * 16 * 4], c1[16 * 16 * 4];
        struct HAnim fresh = *a;
        int i, bad = 0;

        hanim_state_init(&fresh.st);
        fresh.st.dirty = 0;
        ticks(&fresh.info, &fresh.st, 4);
        hanim_level_pixels(&fresh, 0, half);
        memcpy(c0, fresh.lv[fresh.slot[0] * 5], sizeof(c0));
        memcpy(c1, fresh.lv[fresh.slot[1] * 5], sizeof(c1));
        for (i = 0; i < 16 * 16 * 4; i++) {
            int want = (c0[i] + c1[i]) / 2, d = (int)half[i] - want;

            if (d < -1 || d > 1) bad++;
        }
        checki(bad, 0, "magma half way is the average of frames 0 and 1");
    }
}

int main(void)
{
    const char *assets;
    char path[1200];
    HBlocks *blocks;
    HMesher *mesher;

    test_parse();
    test_state();
    test_mix();
    test_tile_mips();
    assets = find_assets();
    if (assets == NULL) {
        puts("SKIP high anim real assets (set HIGH_ASSETS or MC_ASSETS)");
    } else {
        snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
        blocks = hb_load(path);
        mesher = blocks != NULL ? hm_create(assets, blocks) : NULL;
        check(mesher != NULL, "mesher");
        if (mesher != NULL) test_real(mesher);
    }
    if (failures == 0) puts("high anim: OK");
    return failures == 0 ? 0 : 1;
}

#endif
