/* HIGH menu tests: the server list (servers.dat round trip, address parsing, status JSON, row
 * hit-testing), options.txt and the option labels, all without a GPU. Includes render.m with
 * RENDER_NO_METAL. The lang keys of the option screens are checked against en_us.json when the
 * assets are there (HIGH_ASSETS, ./assets or MC_ASSETS). */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high menu (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high menu: %s\n", what);
        failures++;
    }
}

static void check_int(int got, int want, const char *what)
{
    if (got != want) {
        fprintf(stderr, "FAIL high menu: %s: got %d want %d\n", what, got, want);
        failures++;
    }
}

static void check_str(const char *got, const char *want, const char *what)
{
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "FAIL high menu: %s: got \"%s\" want \"%s\"\n", what, got, want);
        failures++;
    }
}

static void test_address(void)
{
    char host[256];
    int port;

    hm_address_parse("example.com", host, sizeof(host), &port);
    check_str(host, "example.com", "host only");
    check_int(port, 25565, "default port");
    hm_address_parse("example.com:25566", host, sizeof(host), &port);
    check_str(host, "example.com", "host:port host");
    check_int(port, 25566, "host:port port");
    hm_address_parse("[::1]:1234", host, sizeof(host), &port);
    check_str(host, "::1", "ipv6 host");
    check_int(port, 1234, "ipv6 port");
    hm_address_parse("host:notaport", host, sizeof(host), &port);
    check_int(port, 25565, "bad port falls back to default");
    check(hm_address_valid("localhost:25565"), "valid address");
    check(!hm_address_valid(""), "empty address is not valid");
}

static void test_status(void)
{
    static const char json[] =
        "{\"version\":{\"name\":\"26.3\",\"protocol\":777},\"players\":{\"max\":20,\"online\":3},"
        "\"description\":{\"text\":\"Hello \",\"extra\":[{\"text\":\"world\",\"color\":\"red\"}]}}";
    HmStatus st;

    memset(&st, 0, sizeof(st));
    check(hm_status_parse(json, strlen(json), &st), "status parses");
    check_int(st.protocol, 777, "protocol");
    check_int(st.online, 3, "online");
    check_int(st.max, 20, "max");
    check(st.has_players, "has players");
    check_str(st.motd.s != NULL ? st.motd.s : "", "Hello world", "motd text");
    hm_status_free(&st);
    check(!hm_status_parse("not json", 8, &st), "garbage is rejected");
}

static void test_base64(void)
{
    size_t n = 0;
    uint8_t *out = hm_b64_decode("SGVsbG8=", 8, &n);
    char *enc = hm_b64_encode((const uint8_t *)"Hello", 5);

    check_int((int)n, 5, "b64 length");
    check(out != NULL && memcmp(out, "Hello", 5) == 0, "b64 decode");
    check(enc != NULL && strcmp(enc, "SGVsbG8=") == 0, "b64 encode");
    free(out);
    free(enc);
}

static void test_servers_dat(void)
{
    HmServerList a, b;
    char path[600];
    int i;

    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    snprintf(path, sizeof(path), "build/test_servers.dat");
    hm_list_add(&a, "Alpha", "alpha.example:25566");
    hm_list_add(&a, "Beta", "beta.example");
    a.s[1].pack_status = 1;
    a.s[0].icon_b64 = strdup("QUJD");
    check(hm_servers_save(&a, path) == 0, "servers.dat saves");
    check(hm_servers_load(&b, path) != 0 || b.n == 2, "servers.dat loads");
    check_int(b.n, 2, "server count");
    if (b.n == 2) {
        check_str(b.s[0].name, "Alpha", "name 0");
        check_str(b.s[0].ip, "alpha.example:25566", "ip 0");
        check_str(b.s[1].name, "Beta", "name 1");
        check_int(b.s[1].pack_status, 1, "acceptTextures true");
        check(b.s[0].icon_b64 != NULL && strcmp(b.s[0].icon_b64, "QUJD") == 0, "icon kept");
    }
    for (i = 0; i < 20; i++) hm_list_add_hidden(&b, "h", "h.example");
    {
        int hidden = 0;

        for (i = 0; i < b.n; i++) hidden += b.s[i].hidden;
        check_int(hidden, 16, "at most 16 hidden servers");
    }
    hm_list_free(&a);
    hm_list_free(&b);
    remove(path);
}

static void test_layout(void)
{
    HmUi u;
    HmW w[HM_MAX_W];
    int n, i, found = 0;

    hm_ui_init(&u, "build/none_servers.dat");
    hm_list_add(&u.servers, "One", "one.example");
    hm_list_add(&u.servers, "Two", "two.example");
    hm_push(&u, HM_SC_SERVERS);
    n = hm_layout(&u, 640, 360, w);
    check_int(n, 8, "eight buttons on the server list");
    for (i = 0; i < n; i++) {
        if (w[i].id == HM_ID_JOIN) { found = 1; check(!w[i].active, "Join is disabled without a selection"); }
    }
    check(found, "join button");
    HmAction a;
    hm_mouse_down(&u, 320, 240, 40.0f, 16.0f, 10.0, &a);
    check_int(a.kind, HM_ACT_ACCOUNT, "Premium opens without a selected server");
    check_int(u.selected, -1, "Premium does not select a server");
    u.premium = 1;
    u.selected = 1;
    n = hm_layout(&u, 640, 360, w);
    for (i = 0; i < n; i++) {
        if (w[i].id == HM_ID_JOIN) check(w[i].active, "Join is enabled with a selection");
        if (w[i].id == HM_ID_DELETE) check(w[i].active, "Delete is enabled with a selection");
        if (w[i].id == HM_ID_ACCOUNT) check_str(w[i].label, "Account", "account switch after sign-in");
    }
    /* rows are 36 px, 305 wide, centred; the first one starts 2 px under the list top (33) */
    check_int(hm_servers_row_at(&u, 640, 360, 320.0f, 40.0f), 0, "row 0 hit");
    check_int(hm_servers_row_at(&u, 640, 360, 320.0f, 35.0f + 36.0f), 1, "row 1 hit");
    check_int(hm_servers_row_at(&u, 640, 360, 10.0f, 40.0f), -1, "left of the list is no row");
    hm_ui_free(&u);
}

static void test_options(void)
{
    char buf[16384];
    size_t n;
    char lab[160];

    hm_opts_defaults();
    check_int((int)hm_opt("fov"), 70, "default fov");
    hm_opts_parse("fov:90\nrenderDistance:16\nenableVsync:false\nparticles:2\nrenderClouds:\"fast\"\nlastServer:my.host:25570\nbogus:1\n");
    check_int((int)hm_opt("fov"), 90, "fov parsed");
    check_int((int)hm_opt("renderDistance"), 16, "render distance parsed");
    check_int((int)hm_opt("enableVsync"), 0, "bool parsed");
    check_int((int)hm_opt("particles"), 2, "enum parsed");
    check_int((int)hm_opt("renderClouds"), 1, "quoted enum parsed");
    check_str(hm_last_server, "my.host:25570", "lastServer");
    hm_opts_parse("fov:500\n");
    check_int((int)hm_opt("fov"), 110, "fov clamped");
    hm_opts_parse("fov:abc\n");
    check_int((int)hm_opt("fov"), 110, "bad value keeps the old one");
    n = hm_opts_text(buf, sizeof(buf));
    check(n > 100, "options text written");
    check(strstr(buf, "fov:110\n") != NULL, "fov line");
    check(strstr(buf, "renderClouds:\"fast\"\n") != NULL, "quoted enum line");
    check(strstr(buf, "enableVsync:false\n") != NULL, "bool line");
    check(strstr(buf, "mouseSensitivity:0.5\n") != NULL, "double line");
    hm_opts_defaults();
    hm_opts_parse(buf);
    check_int((int)hm_opt("renderDistance"), 16, "round trip render distance");
    check_int((int)hm_opt("particles"), 2, "round trip particles");
    hm_opt_label(hm_opt_find("fov"), lab, sizeof(lab));
    check(strstr(lab, "FOV") != NULL, "fov label");
    hm_opt_set_slider(hm_opt_find("renderDistance"), 0.0);
    check_int((int)hm_opt("renderDistance"), 2, "slider min");
    hm_opt_set_slider(hm_opt_find("renderDistance"), 1.0);
    check_int((int)hm_opt("renderDistance"), 32, "slider max");
    hm_opts_defaults();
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

/* every caption the option screens use exists in en_us.json */
static void test_lang(void)
{
    int i, p;
    char vl[96];

    for (i = 0; i < HM_NOPTS; i++) {
        const HmOpt *o = &hm_opts[i];

        if (hc_lang(o->lang) == NULL) {
            fprintf(stderr, "FAIL high menu: missing lang key %s (%s)\n", o->lang, o->key);
            failures++;
        }
        if (o->kind == HO_ENUM) {
            int k;

            for (k = 0; k < hm_enum_count(o); k++) {
                hm_piece(o->vlang, k, vl, sizeof(vl));
                if (hc_lang(vl) == NULL) {
                    fprintf(stderr, "FAIL high menu: missing lang key %s\n", vl);
                    failures++;
                }
            }
        }
    }
    for (p = 0; p < HP_COUNT; p++) {
        HmRow rows[HM_MAX_ROWS];
        int n = hm_page_rows(p, rows), r;

        for (r = 0; r < n; r++) {
            const char *k[2];
            int c;

            k[0] = rows[r].kind == 0 ? NULL : rows[r].a;
            k[1] = rows[r].kind == 0 ? NULL : rows[r].b;
            if (rows[r].kind == 0 && hc_lang(rows[r].text) == NULL) {
                fprintf(stderr, "FAIL high menu: missing header %s\n", rows[r].text);
                failures++;
            }
            for (c = 0; c < 2; c++) {
                if (k[c] != NULL && k[c][0] != '@' && hm_opt_find(k[c]) == NULL) {
                    fprintf(stderr, "FAIL high menu: page %d has unknown option %s\n", p, k[c]);
                    failures++;
                }
            }
        }
    }
}

int main(void)
{
    char assets[1024], path[1100];
    HBlocks *blocks = NULL;
    HMesher *m = NULL;

    test_address();
    test_status();
    test_base64();
    test_servers_dat();
    if (find_assets_dir(assets, sizeof(assets))) {
        snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
        blocks = hb_load(path);
        m = blocks != NULL ? hm_create(assets, blocks) : NULL;
        if (m != NULL) hud_mesher = m;
    }
    test_layout();
    test_options();
    if (m != NULL) {
        test_lang();
        hm_destroy(m);
    } else {
        puts("note: lang keys not checked (no assets)");
    }
    if (blocks != NULL) hb_free(blocks);
    if (failures != 0) {
        fprintf(stderr, "%d high menu checks failed\n", failures);
        return 1;
    }
    puts("high menu tests passed");
    return 0;
}

#endif
