/* HIGH font tests: the font providers of render.m (bitmap, space, unihex, references and filters),
 * the .hex line parser, UTF-8 decoding, advances and wrapping with the unifont glyphs, and the glyph
 * pool of the atlas, all without a GPU. Includes render.m with RENDER_NO_METAL.
 *
 * tests/fixtures/font/unihex.txt is written by tools/font_oracle (the real 26.3 UnihexProvider on the
 * real unifont.zip): advance, pixel width, left and right column and a hash of the rows of sample
 * code points, and totals over the whole provider. The tests that need the Mojang assets read them
 * from $HIGH_ASSETS, ./assets or $MC_ASSETS (the Unifont data comes from `make high-fonts`); they
 * are skipped without them. The hex parser and UTF-8 tests need no data. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>
#include <time.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high font (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high font: %s\n", what);
        failures++;
    }
}

static double now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static const char *find_assets(const char *probe_rel)
{
    const char *candidates[3];
    int i;

    candidates[0] = getenv("HIGH_ASSETS");
    candidates[1] = "./assets";
    candidates[2] = getenv("MC_ASSETS");
    for (i = 0; i < 3; i++) {
        char probe[1100];
        FILE *f;

        if (candidates[i] == NULL || candidates[i][0] == '\0') continue;
        snprintf(probe, sizeof(probe), "%s/minecraft/%s", candidates[i], probe_rel);
        f = fopen(probe, "rb");
        if (f != NULL) {
            fclose(f);
            return candidates[i];
        }
    }
    return NULL;
}

/* ---- no data needed ---- */

static void test_utf8(void)
{
    const char *s = "A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80z";
    int cp, n;

    check(hf_utf8((const unsigned char *)s, strlen(s), &cp) == 1 && cp == 'A', "ASCII");
    check(hf_utf8((const unsigned char *)s + 1, 8, &cp) == 2 && cp == 0xE9, "two bytes");
    check(hf_utf8((const unsigned char *)s + 3, 6, &cp) == 3 && cp == 0x20AC, "three bytes");
    check(hf_utf8((const unsigned char *)s + 6, 4, &cp) == 4 && cp == 0x1F600, "four bytes");
    /* modified UTF-8 (network NBT): a supplementary character as two surrogates, NUL as C0 80 */
    n = hf_utf8((const unsigned char *)"\xED\xA0\xBD\xED\xB8\x80", 6, &cp);
    check(n == 6 && cp == 0x1F600, "a surrogate pair of three bytes each is one code point");
    check(hf_utf8((const unsigned char *)"\xC0\x80", 2, &cp) == 2 && cp == 0, "C0 80 is U+0000");
    check(hf_utf8((const unsigned char *)"\xED\xA0\xBD", 3, &cp) == 3 && cp == 0xFFFD, "a lone surrogate is U+FFFD");
    check(hf_utf8((const unsigned char *)"\xE2\x82", 2, &cp) == 1 && cp == 0xFFFD, "a cut sequence is U+FFFD");
    check(hf_utf8((const unsigned char *)"\xC1\xBF", 2, &cp) == 1 && cp == 0xFFFD, "an overlong sequence is U+FFFD");
    check(hf_utf8((const unsigned char *)"\xF4\x90\x80\x80", 4, &cp) == 1 && cp == 0xFFFD, "above U+10FFFF is U+FFFD");
    {
        const char *p = "\xF0\x9F\x98\x80x";

        check(hud_next_char(&p) == 0x1F600 && *p == 'x', "hud_next_char steps over a whole character");
        p = "\xC0\x80x";
        check(hud_next_char(&p) == 0xFFFD, "a modified NUL does not end a string");
    }
}

static void test_hex_lines(void)
{
    uint32_t rows[16];
    int cp = 0, bits = 0, left, right, i;
    char line[200];

    /* 8 x 16: 32 digits, each row a byte; the rows are left aligned in the 32 bit word */
    check(hf_hex_parse_line("0041:0000000018242442427E424242420000", 37, &cp, rows, &bits) == 1 && cp == 0x41 &&
        bits == 8, "an 8x16 line parses");
    check(rows[0] == 0U && rows[4] == 0x18000000U && rows[5] == 0x24000000U && rows[9] == 0x7E000000U,
        "the rows of an 8x16 glyph");
    hf_hex_dims(rows, bits, &left, &right);
    check(left == 1 && right == 6, "an A is columns 1..6 of its byte");
    /* 16 x 16 */
    for (i = 0; i < 16; i++) memcpy(line + 5 + i * 4, i == 3 ? "8001" : "0000", 4);
    memcpy(line, "4E00:", 5);
    check(hf_hex_parse_line(line, 5 + 64, &cp, rows, &bits) == 1 && cp == 0x4E00 && bits == 16, "a 16x16 line parses");
    check(rows[3] == 0x80010000U, "16 bit rows are left aligned");
    hf_hex_dims(rows, bits, &left, &right);
    check(left == 0 && right == 15, "columns of a 16x16 glyph");
    /* 24 and 32 bit rows, a six digit code point */
    for (i = 0; i < 16; i++) memcpy(line + 7 + i * 6, "FFFFFF", 6);
    memcpy(line, "10FFFF:", 7);
    check(hf_hex_parse_line(line, 7 + 96, &cp, rows, &bits) == 1 && cp == 0x10FFFF && bits == 24 &&
        rows[0] == 0xFFFFFF00U, "a 24 bit line with a six digit code point");
    check(hf_hex_parse_line("01F600:" "80000001800000018000000180000001800000018000000180000001800000018000000180000001"
        "80000001800000018000000180000001800000018000000180000001", 7 + 128, &cp, rows, &bits) == 1 && bits == 32 &&
        rows[15] == 0x80000001U, "a 32 bit line");
    /* an empty bitmap takes its whole width (calculateWidth) */
    memset(rows, 0, sizeof(rows));
    hf_hex_dims(rows, 8, &left, &right);
    check(left == 0 && right == 8, "an empty 8 bit bitmap is 9 columns wide");
    hf_hex_dims(rows, 16, &left, &right);
    check(left == 0 && right == 16, "an empty 16 bit bitmap is 17 columns wide");
    /* invalid lines (UnihexProvider throws; the loader skips them) */
    check(hf_hex_parse_line("041:0000000018242442427E424242420000", 36, &cp, rows, &bits) == 0, "3 digit code point");
    check(hf_hex_parse_line("0000041:0000000018242442427E424242420000", 39, &cp, rows, &bits) == 0, "7 digit code point");
    check(hf_hex_parse_line("0041:0000000018242442427E4242424200", 35, &cp, rows, &bits) == 0, "30 data digits");
    check(hf_hex_parse_line("0041:0000000018242442427e424242420000", 37, &cp, rows, &bits) == 0, "lower case digits are not accepted");
    check(hf_hex_parse_line("0041-0000000018242442427E424242420000", 37, &cp, rows, &bits) == 0, "no colon");
    check(hf_hex_parse_line("00G1:0000000018242442427E424242420000", 37, &cp, rows, &bits) == 0, "bad code point digit");
    check(hf_hex_parse_line("0041:0000000018242442427E42424242000G", 37, &cp, rows, &bits) == 0, "bad data digit");
    check(hf_hex_parse_line("0041:0000000018242442427E424242420000\r\n", 39, &cp, rows, &bits) == 1, "a line end is dropped");
}

/* the zip reader: a stored and a deflated entry */
static void test_zip(void)
{
    static const char text[] = "0041:0000000018242442427E424242420000\n0042:0000000078444478444444440000000078\n";
    uint8_t zip[600];
    size_t n = 0, outn = 0, comp;
    uint8_t *out;
    uint32_t crc = (uint32_t)crc32(0L, (const Bytef *)text, (uInt)(sizeof(text) - 1U));
    uint8_t def[200];
    z_stream zs;
    const char name[] = "a/b.hex";

    memset(&zs, 0, sizeof(zs));
    deflateInit2(&zs, 9, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY);
    zs.next_in = (Bytef *)(uintptr_t)text;
    zs.avail_in = (uInt)(sizeof(text) - 1U);
    zs.next_out = def;
    zs.avail_out = sizeof(def);
    deflate(&zs, Z_FINISH);
    comp = zs.total_out;
    deflateEnd(&zs);
#define W16(v) do { zip[n++] = (uint8_t)(v); zip[n++] = (uint8_t)((v) >> 8); } while (0)
#define W32(v) do { W16((v) & 0xFFFFU); W16(((v) >> 16) & 0xFFFFU); } while (0)
    {
        size_t lho = n, cd;

        W32(0x04034B50U); W16(20U); W16(0U); W16(8U); W16(0U); W16(0U); W32(crc); W32((uint32_t)comp);
        W32((uint32_t)(sizeof(text) - 1U)); W16((unsigned)(sizeof(name) - 1U)); W16(0U);
        memcpy(zip + n, name, sizeof(name) - 1U); n += sizeof(name) - 1U;
        memcpy(zip + n, def, comp); n += comp;
        cd = n;
        W32(0x02014B50U); W16(20U); W16(20U); W16(0U); W16(8U); W16(0U); W16(0U); W32(crc); W32((uint32_t)comp);
        W32((uint32_t)(sizeof(text) - 1U)); W16((unsigned)(sizeof(name) - 1U)); W16(0U); W16(0U); W16(0U); W16(0U);
        W32(0U); W32((uint32_t)lho);
        memcpy(zip + n, name, sizeof(name) - 1U); n += sizeof(name) - 1U;
        {
            size_t cdsize = n - cd;

            W32(0x06054B50U); W16(0U); W16(0U); W16(1U); W16(1U); W32((uint32_t)cdsize); W32((uint32_t)cd); W16(0U);
        }
    }
#undef W16
#undef W32
    McBytes pack = {zip, n};
    HfZipIndex index = hf_zip_index(pack);
    check(index.slots != NULL, "a pack has a directory index");
    char *member = hf_zip_entry(pack, &index, name, &outn);
    check(member && outn == sizeof(text) - 1U && !memcmp(member, text, outn), "indexed deflate member");
    free(member);
    check(!hf_zip_entry(pack, &index, "overlay/a/b.hex", &outn), "missing overlay entry");
    check(!hf_zip_entry(pack, &index, "a/b.he", &outn), "prefix is not a match");
    free(index.slots);
    index = hf_zip_index((McBytes){zip, n - 1});
    check(!index.slots, "truncated pack is not indexed");
    member = hf_zip_entry(pack, &index, name, &outn);
    check(member && outn == sizeof(text) - 1U && !memcmp(member, text, outn), "unindexed lookup");
    free(member);
    out = hf_zip_hex(zip, n, &outn);
    check(out != NULL && outn == sizeof(text) - 1U && memcmp(out, text, outn) == 0, "a deflated .hex entry is read back");
    if (out != NULL) {
        HFHex *h = hf_hex_index(out, outn);
        size_t dl = 0;
        const char *d;

        check(h != NULL, "the .hex text is indexed");
        if (h != NULL) {
            d = hf_hex_find(h, 0x41, &dl);
            check(d != NULL && dl == 32U && strncmp(d, "0000000018242442427E424242420000", 32) == 0, "U+0041 is found");
            check(hf_hex_find(h, 0x42, &dl) == NULL, "a line with 34 digits is skipped");
            check(hf_hex_find(h, 0x43, &dl) == NULL, "an absent code point is not found");
            hf_hex_free(h);
        }
    }
    check(hf_zip_hex(zip, 10U, &outn) == NULL, "a truncated zip gives nothing");
}

/* ---- with the assets ---- */

typedef struct { int cp, adv, width, left, right; uint32_t hash; int absent; } OracleGlyph;

static uint32_t row_hash(const uint32_t rows[16], int left, int right)
{
    uint32_t mask = 0U, h = 0x811C9DC5U;
    int i, b;

    for (i = left; i <= right && i < 32; i++) mask |= 1U << (31 - i);
    for (i = 0; i < 16; i++) {
        uint32_t v = rows[i] & mask;

        for (b = 0; b < 4; b++) {
            h ^= (v >> (b * 8)) & 0xFFU;
            h *= 0x01000193U;
        }
    }
    return h;
}

static int unihex_index(const HFont *f, int jp)
{
    int i;

    for (i = 0; i < f->nprov; i++) {
        if (f->prov[i].kind == HFP_UNIHEX && ((f->prov[i].fj == 1) == (jp != 0))) return i;
    }
    return -1;
}

static void test_oracle(const char *assets, const char *fixture)
{
    FILE *fp = fopen(fixture, "r");
    HFont *f = hf_open(assets, "default", 0, 0);
    char line[200];
    int nglyph = 0, pi;
    long all_count = 0, all_sum = 0;
    uint32_t all_xor = 0U;
    long want_count = -1, want_sum = -1;
    uint32_t want_xor = 0U;
    HFProvider *p;

    check(fp != NULL, "the oracle fixture opens");
    check(f != NULL, "the default font opens");
    if (fp == NULL || f == NULL) { if (fp != NULL) fclose(fp); hf_close(f); return; }
    (void)hf_get(f, 0xE01);                             /* loads the unihex zip */
    pi = unihex_index(f, 0);
    check(pi >= 0, "the default font has an unihex provider without the jp filter");
    if (pi < 0) { fclose(fp); hf_close(f); return; }
    p = &f->prov[pi];
    check(p->hex != NULL, "unifont.zip is read");
    while (p->hex != NULL && fgets(line, sizeof(line), fp) != NULL) {
        OracleGlyph g;
        char tag[16];

        if (line[0] == '#') continue;
        memset(&g, 0, sizeof(g));
        if (sscanf(line, "%15s %x", tag, (unsigned *)&g.cp) < 2) continue;
        if (strcmp(tag, "ALL") == 0) {
            unsigned x;

            sscanf(line, "ALL %ld %ld %x", &want_count, &want_sum, &x);
            want_xor = x;
        } else if (strcmp(tag, "ABSENT") == 0) {
            size_t dl;

            check(hf_hex_find(p->hex, g.cp, &dl) == NULL, "an absent glyph of the oracle is absent");
        } else if (strcmp(tag, "GLYPH") == 0) {
            size_t dl = 0;
            const char *d;
            uint32_t rows[16];
            int left = 0, width, adv;
            char what[80];

            sscanf(line, "GLYPH %x %d %d %d %d %x", (unsigned *)&g.cp, &g.adv, &g.width, &g.left, &g.right, &g.hash);
            d = hf_hex_find(p->hex, g.cp, &dl);
            snprintf(what, sizeof(what), "U+%04X is in the hex data", g.cp);
            check(d != NULL, what);
            if (d == NULL) continue;
            width = hf_unihex_dims(p, g.cp, d, dl, rows, &left);
            adv = width / 2 + 1;
            snprintf(what, sizeof(what), "U+%04X advance %d (oracle %d)", g.cp, adv, g.adv);
            check(adv == g.adv, what);
            snprintf(what, sizeof(what), "U+%04X pixel width %d (oracle %d)", g.cp, width, g.width);
            check(width == g.width, what);
            snprintf(what, sizeof(what), "U+%04X columns %d..%d (oracle %d..%d)", g.cp, left, left + width - 1, g.left, g.right);
            check(left == g.left && left + width - 1 == g.right, what);
            snprintf(what, sizeof(what), "U+%04X row hash %08X (oracle %08X)", g.cp, row_hash(rows, left, left + width - 1), g.hash);
            check(row_hash(rows, left, left + width - 1) == g.hash, what);
            nglyph++;
        }
    }
    fclose(fp);
    /* the totals over the whole provider (the same numbers as UnihexProvider.getSupportedGlyphs) */
    if (p->hex != NULL) {
        size_t slot;

        for (slot = 0; slot < p->hex->cap; slot++) {
            size_t dl;
            const char *d;
            uint32_t rows[16];
            int cp, left = 0, width;

            if (p->hex->key[slot] == 0U) continue;
            cp = (int)p->hex->key[slot] - 1;
            d = hf_hex_find(p->hex, cp, &dl);
            width = hf_unihex_dims(p, cp, d, dl, rows, &left);
            all_count++;
            all_sum += width / 2 + 1;
            all_xor ^= row_hash(rows, left, left + width - 1) * 31U + (uint32_t)cp;
        }
        check(all_count == want_count, "the number of unifont glyphs is the oracle's");
        check(all_sum == want_sum, "the sum of the advances of all glyphs is the oracle's");
        check(all_xor == want_xor, "the hash over all glyphs is the oracle's");
        printf("high font: %d sample glyphs and %ld glyphs (advance sum %ld) match the 26.3 UnihexProvider\n",
            nglyph, all_count, all_sum);
    }
    hf_close(f);
}

static void test_fallback(const char *assets)
{
    HFont *f = hf_open(assets, "default", 0, 0), *u = hf_open(assets, "default", 1, 0), *j = hf_open(assets, "default", 0, 1);
    const HFGlyph *g;
    int pj, pn, cp = 0;
    size_t slot;

    check(f != NULL && u != NULL && j != NULL, "the font opens with the options");
    if (f == NULL || u == NULL || j == NULL) { hf_close(f); hf_close(u); hf_close(j); return; }
    /* default options: space, then the bitmap fonts, then unifont */
    check(hf_get(f, ' ')->kind == HFG_EMPTY && hf_get(f, ' ')->advance == 4.0f, "space: the space provider (4), not unifont (5)");
    check(hf_get(f, 0x200C)->kind == HFG_EMPTY && hf_get(f, 0x200C)->advance == 0.0f, "U+200C advances 0");
    g = hf_get(f, 'A');
    check(g->kind == HFG_BITMAP && g->advance == 6.0f && g->sw == 8 && g->sh == 8, "A: the ascii.png bitmap, advance 6");
    check(g->up == 0.0f && g->down == 8.0f && g->right == 8.0f, "A: an 8x8 quad at the line top");
    g = hf_get(f, 0xE9);
    check(g->kind == HFG_BITMAP && g->up == -3.0f && g->down == 9.0f, "e acute: accented.png, height 12 ascent 10");
    g = hf_get(f, 0x3B1);
    check(g->kind == HFG_BITMAP, "alpha: nonlatin_european.png");
    g = hf_get(f, 0xE01);
    check(g->kind == HFG_UNIHEX && g->advance == 4.0f && g->shadow == 0.5f && g->bold == 0.5f, "Thai ko kai: unifont, advance 4, shadow and bold offset 0.5");
    check(g->right == 3.0f && g->up == 0.0f && g->down == 8.0f, "a 6 wide unifont glyph is 3 x 8 pixels (oversample 2)");
    g = hf_get(f, 0x65E5);
    check(g->kind == HFG_UNIHEX && g->advance == 9.0f && g->sw == 16 && g->right == 8.0f, "a CJK glyph: 16 wide, advance 9");
    g = hf_get(f, 0x10FFFF);
    check(g->kind == HFG_MISSING && g->advance == 6.0f, "no provider: the missing glyph, advance 6");
    /* uniform: the bitmap providers (filter uniform false) are out, everything is unifont */
    check(hf_get(u, 'A')->kind == HFG_UNIHEX && hf_get(u, 'A')->advance == 4.0f, "uniform: A is the unifont A (advance 4)");
    check(hf_get(u, 0xE9)->kind == HFG_UNIHEX, "uniform: e acute is unifont");
    check(hf_get(u, ' ')->kind == HFG_EMPTY && hf_get(u, ' ')->advance == 4.0f, "uniform: space still comes from the space provider");
    /* jp: the patch provider goes before the others, so its glyphs win */
    pj = unihex_index(j, 1);
    pn = unihex_index(j, 0);
    check(pj >= 0 && pn >= 0 && pj < pn, "jp: the patch provider is before the main unihex provider");
    (void)hf_get(j, 0xE01);
    (void)hf_get(f, 0xE01);
    if (pj >= 0) {
        HFProvider *jpp = &j->prov[pj];

        if (jpp->hex == NULL && !jpp->hex_tried) { jpp->hex_tried = 1; jpp->hex = hf_hex_load(jpp->hex_path); }
        check(jpp->hex != NULL, "the jp patch zip is read");
        for (slot = 0; jpp->hex != NULL && slot < jpp->hex->cap; slot++) {
            if (jpp->hex->key[slot] != 0U && (int)jpp->hex->key[slot] - 1 >= 0x3000) { cp = (int)jpp->hex->key[slot] - 1; break; }
        }
        check(cp != 0, "the jp patch has a CJK glyph");
        if (cp != 0) {
            check(hf_get(j, cp)->prov == pj, "jp: a code point of the patch comes from the patch");
            check(hf_get(f, cp)->kind == HFG_UNIHEX && hf_get(f, cp)->prov != pj, "default: the same code point comes from the main unifont");
        }
    }
    hf_close(f); hf_close(u); hf_close(j);
}

/* references with filters: the filter of a reference is merged into the providers it includes */
static void test_include(const char *assets)
{
    HFont *f = hf_open(assets, "default", 0, 0);
    int i, n_default_bitmaps = 0, filtered = 0, space = 0, hex = 0;

    check(f != NULL, "the font opens");
    if (f == NULL) return;
    for (i = 0; i < f->nprov; i++) {
        if (f->prov[i].kind == HFP_BITMAP) { n_default_bitmaps++; if (f->prov[i].fu == 0) filtered++; }
        if (f->prov[i].kind == HFP_SPACE) space++;
        if (f->prov[i].kind == HFP_UNIHEX) hex++;
    }
    check(space == 1 && n_default_bitmaps == 3 && filtered == 3, "include/default's 3 bitmaps carry the filter uniform=false of the reference");
    check(hex == 2, "include/unifont: the jp patch and the main unifont");
    check(f->prov[0].kind == HFP_SPACE, "providers keep the order of the references");
    hf_close(f);
}

static void test_widths(HMesher *m, HFont *f)
{
    HcText t;
    HcLines lines;
    int i;
    float total = 0.0f;
    static const int small_caps[3] = { 0xE01, 0x627, 0x902 };     /* Thai, Arabic and Devanagari: only unifont has them */
    char s[64] = "";
    size_t n = 0;

    hud_mesher = m;
    /* the advances of the oracle (4 1 2) */
    for (i = 0; i < 3; i++) {
        n += put_utf8(s + n, (unsigned)small_caps[i]);
        total += hf_get(f, small_caps[i])->advance;
    }
    s[n] = '\0';
    check(total == 7.0f && hud_text_width(s) == 7, "the width of unifont text is the sum of the unifont advances");
    check(hud_text_width("\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E") == 27, "three CJK characters are 3 x 9");
    check(hud_text_width("\xF0\x9F\x98\x80") == (int)hf_get(f, 0x1F600)->advance && hf_get(f, 0x1F600)->kind == HFG_UNIHEX,
        "a four byte character is one glyph");
    /* bold adds the glyph's own bold offset: 1 for a bitmap glyph, 0.5 for unifont, and the width is rounded up */
    hc_text_plain_set(&t, "\xC2\xA7l\xE0\xB8\x81\xD8\xA7\xE0\xA4\x82", hc_style_none());     /* bold, the same three characters */
    check(hc_text_width(&t) == 9, "bold unifont: 7 + 3 x 0.5 = 8.5 rounds up to 9");
    hc_text_free(&t);
    hc_text_plain_set(&t, "\xC2\xA7lAB", hc_style_none());
    check(hc_text_width(&t) == 14, "bold bitmap glyphs: 2 x (6 + 1)");
    hc_text_free(&t);
    /* wrapping: 25 CJK characters of advance 9 into 100 pixels: 11, 11 and 3 */
    {
        char cjk[200] = "";

        n = 0;
        for (i = 0; i < 25; i++) n += put_utf8(cjk + n, 0x4E00U + (unsigned)i);
        cjk[n] = '\0';
        hc_text_plain_set(&t, cjk, hc_style_none());
        hc_wrap(&t, 100, 0, &lines);
        check(lines.n == 3, "25 CJK characters wrap into 3 lines at 100 pixels");
        if (lines.n == 3) {
            check(lines.line[0].len == 33 && lines.line[1].len == 33 && lines.line[2].len == 9, "11, 11 and 3 characters");
        }
        hc_lines_free(&lines);
        hc_text_free(&t);
    }
}

static uint32_t tile_hash(HMesher *m, const HFGlyph *g)
{
    int ox = (hf_pool.cx + g->tile % hf_pool.cw) * 16, oy = (hf_pool.cy + g->tile / hf_pool.cw) * 16, x, y;
    uint32_t rows[16];

    for (y = 0; y < 16; y++) {
        rows[y] = 0U;
        for (x = 0; x < g->sw; x++) {
            if (m->atlas[((size_t)(oy + y) * ATLAS_SIZE + (size_t)(ox + x)) * 4U + 3U] != 0U) rows[y] |= 1U << (31 - (g->uleft + x));
        }
    }
    return row_hash(rows, g->uleft, g->uleft + g->sw - 1);
}

static void test_bake(HMesher *m, HFont *f)
{
    HudBatch b;
    const HFGlyph *g = hf_get(f, 0xE01), *star = hf_get(f, 0x378), *miss = hf_get(f, 0x10FFFF);
    int xy[8], n, x, y, lit = 0;
    double t0;
    int i, baked = 0;

    memset(&b, 0, sizeof(b));
    hud_mesher = m;
    hud_batch = &b;
    (void)hf_take_dirty(m, xy, 4);
    hf_emit(f, g, 10.0f, 20.0f, 0xFFFFFFFFU, 0, 0);
    check(b.n == 4U && g->tile >= 0, "an unihex glyph bakes and makes one quad");
    check(b.v[0].x == 10.0f && b.v[2].x == 13.0f && b.v[0].y == 20.0f && b.v[1].y == 28.0f, "its quad is 3 x 8 at the pen");
    n = hf_take_dirty(m, xy, 4);
    check(n == 1, "one new tile is pending for the GPU");
    check(n == 1 && xy[0] % 16 == 0 && xy[1] % 16 == 0 && xy[0] >= 0 && xy[1] >= 0, "the tile is a 16x16 cell of the atlas");
    check(hf_take_dirty(m, xy, 4) == 0, "the pending list is empty once taken");
    hf_emit(f, g, 0.0f, 0.0f, 0xFFFFFFFFU, 0, 0);
    check(hf_take_dirty(m, xy, 4) == 0, "a glyph that is baked is not baked again");
    {
        unsigned want = 0xC1CE2EBBU;

        check(tile_hash(m, g) == want, "the baked pixels have the row hash of the oracle (U+0E01)");
    }
    /* bold: two quads, 0.1 thicker all round, a bold offset apart */
    b.n = 0;
    hf_emit(f, g, 0.0f, 0.0f, 0xFFFFFFFFU, 0, 1);
    check(b.v[0].x == -0.1f && b.v[2].x == 3.1f && b.v[0].y == -0.1f && b.v[1].y == 8.1f, "bold adds 0.1 of thickness");
    /* italic: shear 1 - 0.25 up at the top, 1 - 0.25 down at the bottom */
    b.n = 0;
    hf_emit(f, g, 0.0f, 0.0f, 0xFFFFFFFFU, 1, 0);
    check(b.v[0].x == 1.0f && b.v[1].x == -1.0f && b.v[2].x == 2.0f && b.v[3].x == 4.0f, "italic shears the quad by +1 at the top and -1 at the bottom");
    b.n = 0;
    hf_emit(f, hf_get(f, 0xE9), 0.0f, 0.0f, 0xFFFFFFFFU, 1, 0);
    check(b.v[0].x == 1.75f && b.v[1].x == -1.25f, "italic of a glyph taller than the line: shear from its own top and bottom");
    /* the star: unifont glyph 14 wide */
    b.n = 0;
    hf_emit(f, star, 0.0f, 0.0f, 0xFFFFFFFFU, 0, 0);
    check(b.n == 4U && b.v[2].x == 7.0f, "a 14 wide unifont glyph is 7 pixels wide");
    /* the missing glyph: the 5x8 box */
    b.n = 0;
    hf_emit(f, miss, 0.0f, 0.0f, 0xFFFFFFFFU, 0, 0);
    check(b.n == 4U && b.v[2].x == 5.0f, "the missing glyph is 5 wide");
    for (y = 0; y < 8; y++) {
        for (x = 0; x < 5; x++) {
            int ox = (hf_pool.cx + miss->tile % hf_pool.cw) * 16, oy = (hf_pool.cy + miss->tile / hf_pool.cw) * 16;
            int on = m->atlas[((size_t)(oy + y) * ATLAS_SIZE + (size_t)(ox + x)) * 4U + 3U] != 0U;
            int edge = x == 0 || x == 4 || y == 0 || y == 7;

            if (on == edge) lit++;
        }
    }
    check(lit == 40, "the missing glyph is a one pixel frame");
    /* the pool: more glyphs than tiles start it over without failing */
    t0 = now_ms();
    for (i = 0; i < hf_pool.ntiles + 500; i++) {
        const HFGlyph *c = hf_get(f, 0x4E00 + i);

        b.n = 0;
        hf_emit(f, c, 0.0f, 0.0f, 0xFFFFFFFFU, 0, 0);
        if (b.n == 4U && c->tile >= 0) baked++;
    }
    check(baked == hf_pool.ntiles + 500, "every glyph of a long run bakes (the pool starts over when full)");
    check(hf_pool.epoch >= 2U, "the pool started over once it was full");
    printf("high font: %d glyphs baked in %.1f ms (pool of %d tiles, %u epoch(s))\n", baked, now_ms() - t0,
        hf_pool.ntiles, hf_pool.epoch);
    hud_batch = NULL;
    free(b.v);
}

static void test_bitmap_spacing(const char *assets)
{
    /* A fully opaque square with height -3 gives (int)(0.5 - 3) + 1 in
     * the 26.3 BitmapProvider. The out-of-view glyph moves the pen back. */
    const char json[] = "{\"type\":\"bitmap\",\"file\":\"minecraft:block/white_concrete.png\","
        "\"chars\":[\"X\"],\"ascent\":-2000,\"height\":-3}";
    HFont *font = hf_open(assets, "test_spacing", 0, 0);
    HJson *def = hjson_parse(json, sizeof(json) - 1U);
    if (font && def) {
        hf_add_provider(font, def, -1, -1, 0);
        check(font->nprov == 1 && !font->bitmap_pixels, "bitmap loading waits for a matching glyph");
        const HFGlyph *g = hf_get(font, 'X');
        check(g->kind == HFG_BITMAP && g->advance == -1 && g->up == 2007, "negative-height bitmap moves the pen back");
        size_t used = font->bitmap_pixels;
        check(used && hf_get(font, 'X') == g && font->bitmap_pixels == used, "repeated glyph shares the decoded bitmap");
    } else {
        check(false, "load bitmap spacing fixture");
    }
    hjson_free(def);
    hf_close(font);
}

static void test_large_bitmap(HMesher *m)
{
    uint8_t pixels[48 * 24 * 4] = {0};
    int cp = 0xE100;
    HFProvider provider = { .kind = HFP_BITMAP, .fu = -1, .fj = -1,
        .img = {48, 24, pixels}, .cell_w = 48, .cell_h = 24, .ascent = 8, .scale = 0.5f,
        .grid = &cp, .gcols = 1, .grows = 1 };
    HFont font = { .prov = &provider, .nprov = 1 };
    for (int y = 3; y <= 21; y++) {
        for (int x = 5; x <= 40; x++) {
            uint8_t *pixel = pixels + (y * 48 + x) * 4;
            pixel[0] = (uint8_t)x;
            pixel[1] = (uint8_t)y;
            pixel[3] = 255;
        }
    }
    HFGlyph *g = hf_get_locked(&font, cp);
    check(g && g->sw == 36 && g->sh == 19 && g->left == 2.5f && g->advance == 22,
        "cropping a padded rank badge preserves its placement and advance");
    int next = hf_pool.next;
    if (g && hf_bake_locked(&font, g) && g->tile < -1) {
        int cell = -2 - g->tile, ox = (cell % ATLAS_CELLS) * 16, oy = (cell / ATLAS_CELLS) * 16;
        const uint8_t *last = m->atlas + ((size_t)(oy + 18) * ATLAS_SIZE + (size_t)(ox + 35)) * 4U;
        check(last[0] == 40 && last[1] == 21 && last[3] == 255, "the badge includes its last texel");
        check(hf_bake_locked(&font, g) && hf_pool.next == next, "drawing a badge leaves letter tiles intact");
        hf_release_large(&font, m);
        check(!m->cells[cell] && !m->cells[cell + ATLAS_CELLS + 2], "unloading a badge frees its atlas cells");
    } else {
        check(false, "large badge gets a dedicated atlas rectangle");
    }
    hf_free_glyphs(&font);
}

static void test_obfuscated(HFont *f)
{
    int i, ok = 0, w, bitmap = 0, unihex = 0;

    for (i = 0; i < 200; i++) {
        int c = "Aa1!i"[i % 5], r = hf_random_of_width(f, c, (uint32_t)i * 2654435761U);
        const HFGlyph *g = hf_get(f, r);

        w = hf_ceil_width(hf_get(f, c)->advance);
        if (hf_ceil_width(g->advance) == w) ok++;
        if (g->kind == HFG_BITMAP) bitmap++;
        if (g->kind == HFG_UNIHEX) unihex++;
    }
    check(ok == 200, "an obfuscated glyph has the width of the glyph it replaces");
    check(bitmap > 0 && unihex > 0, "obfuscated glyphs come from the bitmap and the unifont providers");
    printf("high font: 200 obfuscated picks: %d bitmap, %d unifont\n", bitmap, unihex);
}

int main(void)
{
    const char *assets = find_assets("textures/font/ascii.png");
    char path[1200], fixture[1200];
    HMesher *mesher;
    HBlocks *blocks;
    HFont *f;
    double t0;

    test_utf8();
    test_hex_lines();
    test_zip();
    if (assets == NULL) {
        puts("SKIP high font data tests (no assets: set HIGH_ASSETS or MC_ASSETS)");
        return failures != 0 ? 1 : 0;
    }
    if (find_assets("font/unifont.zip") == NULL || find_assets("font/include/unifont.json") == NULL) {
        puts("SKIP high font data tests (no Unifont data: run make high-fonts)");
        return failures != 0 ? 1 : 0;
    }
    snprintf(fixture, sizeof(fixture), "tests/fixtures/font/unihex.txt");
    t0 = now_ms();
    test_oracle(assets, fixture);
    printf("high font: oracle comparison took %.0f ms\n", now_ms() - t0);
    test_include(assets);
    test_fallback(assets);
    test_bitmap_spacing(assets);
    snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
    blocks = hb_load(path);
    check(blocks != NULL, "blocks.json loads");
    if (blocks == NULL) return 1;
    mesher = hm_create(assets, blocks);
    check(mesher != NULL, "the mesher loads");
    if (mesher == NULL) return 1;
    hud_mesher = mesher;
    f = hf_cur();
    check(f != NULL, "the default font of the HUD opens");
    if (f != NULL) {
        t0 = now_ms();
        (void)hf_get(f, 0xE01);
        printf("high font: the unifont zip is loaded and indexed in %.0f ms\n", now_ms() - t0);
        test_widths(mesher, f);
        test_bake(mesher, f);
        test_large_bitmap(mesher);
        test_obfuscated(f);
    }
    hm_destroy(mesher);
    hb_free(blocks);
    if (failures != 0) {
        fprintf(stderr, "high font: %d failure(s)\n", failures);
        return 1;
    }
    puts("high font: ok");
    return 0;
}

#endif
