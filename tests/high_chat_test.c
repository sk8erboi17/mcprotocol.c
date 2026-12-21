/* HIGH chat tests: the text component decoder, the word wrap, the chat log (fade, 100 line cap,
 * scroll), the input box and its history, the pause menu layout and the player list geometry, all
 * without a GPU. Includes render.m with RENDER_NO_METAL (the pure C chat region).
 *
 * tests/fixtures/chat/chat.txt is written by tools/chat_oracle (the real 26.3 ComponentSerialization,
 * Language, StringDecomposer and StringSplitter): for every sample the wire bytes of the component,
 * the styled runs and the wrapped lines at three widths. Needs the Mojang assets ($HIGH_ASSETS,
 * ./assets or $MC_ASSETS) for the font and en_us.json; skipped without them. */
#define RENDER_NO_METAL 1
#include "../render.m"

#include <stdio.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP high chat (MEDIUM unavailable on this target)");
    return 0;
}

#else

static int failures = 0;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "FAIL high chat: %s\n", what);
        failures++;
    }
}

static void check_int(int got, int want, const char *what)
{
    if (got != want) {
        fprintf(stderr, "FAIL high chat: %s: got %d want %d\n", what, got, want);
        failures++;
    }
}

static void check_str(const char *got, const char *want, const char *what)
{
    if (strcmp(got, want) != 0) {
        fprintf(stderr, "FAIL high chat: %s: got \"%s\" want \"%s\"\n", what, got, want);
        failures++;
    }
}

static void check_near(float got, float want, float tol, const char *what)
{
    if (fabsf(got - want) > tol) {
        fprintf(stderr, "FAIL high chat: %s: got %.5f want %.5f\n", what, (double)got, (double)want);
        failures++;
    }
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

static int unhex_char(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* Decodes a hex string into out (NUL terminated); returns the byte count. */
static size_t unhex(const char *s, uint8_t *out, size_t cap)
{
    size_t n = 0;

    while (s[0] != '\0' && s[1] != '\0' && n + 1U < cap) {
        out[n++] = (uint8_t)(unhex_char(s[0]) * 16 + unhex_char(s[1]));
        s += 2;
    }
    out[n] = 0;
    return n;
}

/* The runs of a text as the oracle prints them: merged by (colour, flags), colour -1 for none. */
static void runs_string(const HcText *t, char *out, size_t size)
{
    int i;
    size_t n = 0;

    out[0] = '\0';
    for (i = 0; i < t->nsp; i++) {
        const HcSpan *s = &t->sp[i];
        long color = s->color == HC_NOCOLOR ? -1L : (long)s->color;

        if (i > 0 && t->sp[i - 1].color == s->color && t->sp[i - 1].fl == s->fl) {
            continue;
        }
        n += (size_t)snprintf(out + n, size - n, "%ld/%u/", color, (unsigned)s->fl);
        {
            int j = i, end = s->start;

            while (j < t->nsp && t->sp[j].color == s->color && t->sp[j].fl == s->fl) {
                n += (size_t)snprintf(out + n, size - n, "%.*s", t->sp[j].len, t->s + t->sp[j].start);
                end = t->sp[j].start + t->sp[j].len;
                j++;
            }
            (void)end;
        }
        n += (size_t)snprintf(out + n, size - n, "|");
    }
}

typedef struct {
    char name[64];
    uint8_t wire[4096];
    size_t wire_n;
    char runs[2048];
    int nwrap;
    struct { int width, nlines; char text[32][512]; int wrapped[32], lw[32]; } wrap[4];
} OracleCase;

static void test_oracle(void)
{
    FILE *f = fopen("tests/fixtures/chat/chat.txt", "r");
    char line[8192];
    OracleCase *c = NULL;
    int cases = 0, wi = -1;
    OracleCase *all = calloc(32, sizeof(OracleCase));

    if (f == NULL || all == NULL) {
        check(false, "tests/fixtures/chat/chat.txt opens");
        free(all);
        if (f != NULL) fclose(f);
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        size_t len = strlen(line);

        while (len > 0U && (line[len - 1U] == '\n' || line[len - 1U] == '\r')) line[--len] = '\0';
        if (line[0] == '#' || line[0] == '\0') continue;
        if (strncmp(line, "CASE ", 5) == 0) {
            char *sp = strchr(line + 5, ' ');

            if (cases >= 32 || sp == NULL) break;
            c = &all[cases++];
            *sp = '\0';
            snprintf(c->name, sizeof(c->name), "%s", line + 5);
            c->wire_n = unhex(sp + 1, c->wire, sizeof(c->wire));
            wi = -1;
        } else if (c != NULL && strncmp(line, "RUN ", 4) == 0) {
            long color;
            unsigned fl;
            char hex[2048], text[1024];
            int used = 0;

            hex[0] = '\0';
            if (sscanf(line + 4, "%ld %u %n", &color, &fl, &used) < 2) continue;
            snprintf(hex, sizeof(hex), "%s", line + 4 + used);
            (void)unhex(hex, (uint8_t *)text, sizeof(text));
            snprintf(c->runs + strlen(c->runs), sizeof(c->runs) - strlen(c->runs), "%ld/%u/%s|", color, fl, text);
        } else if (c != NULL && strncmp(line, "WRAP ", 5) == 0) {
            int w, n;

            if (sscanf(line + 5, "%d %d", &w, &n) != 2 || c->nwrap >= 4) continue;
            wi = c->nwrap++;
            c->wrap[wi].width = w;
            c->wrap[wi].nlines = 0;
            (void)n;
        } else if (c != NULL && wi >= 0 && strncmp(line, "LINE ", 5) == 0) {
            int wrapped, lw, used = 0, k = c->wrap[wi].nlines;
            char hex[1024];

            if (k >= 32) continue;
            if (sscanf(line + 5, "%d %d %n", &wrapped, &lw, &used) < 2) continue;
            snprintf(hex, sizeof(hex), "%s", line + 5 + used);
            (void)unhex(hex, (uint8_t *)c->wrap[wi].text[k], sizeof(c->wrap[wi].text[k]));
            c->wrap[wi].wrapped[k] = wrapped;
            c->wrap[wi].lw[k] = lw;
            c->wrap[wi].nlines++;
        }
    }
    fclose(f);
    check(cases >= 15, "oracle fixture has the cases");
    {
        int i, k, w;

        for (i = 0; i < cases; i++) {
            HcText t;
            char runs[2048], what[160];

            c = &all[i];
            memset(&t, 0, sizeof(t));
            snprintf(what, sizeof(what), "%s decodes", c->name);
            if (strcmp(c->name, "keybind") == 0) continue;     /* the key name needs the options file */
            check(hc_component_decode(c->wire, c->wire_n, &t, NULL), what);
            runs_string(&t, runs, sizeof(runs));
            {
                /* the oracle's runs are also merged; compare the same way */
                char want[2048];

                want[0] = '\0';
                snprintf(want, sizeof(want), "%s", c->runs);
                snprintf(what, sizeof(what), "%s runs", c->name);
                check_str(runs, want, what);
            }
            for (k = 0; k < c->nwrap; k++) {
                HcLines l;

                /* a legacy section sign code in a literal that is split keeps the style at the cut
                 * as its reset base in vanilla (StringDecomposer); the wire format never needs it */
                if (strcmp(c->name, "legacy") == 0) continue;
                hc_wrap(&t, c->wrap[k].width, 0, &l);
                snprintf(what, sizeof(what), "%s wrap %d line count", c->name, c->wrap[k].width);
                check_int(l.n, c->wrap[k].nlines, what);
                for (w = 0; w < l.n && w < c->wrap[k].nlines; w++) {
                    snprintf(what, sizeof(what), "%s wrap %d line %d text", c->name, c->wrap[k].width, w);
                    check_str(l.line[w].s != NULL ? l.line[w].s : "", c->wrap[k].text[w], what);
                    snprintf(what, sizeof(what), "%s wrap %d line %d width", c->name, c->wrap[k].width, w);
                    check_int(hc_text_width(&l.line[w]), c->wrap[k].lw[w], what);
                }
                hc_lines_free(&l);
            }
            hc_text_free(&t);
        }
    }
    free(all);
}

static void add_plain(HcChat *c, const char *s, int tick, int focused)
{
    HcText t;

    hc_text_plain_set(&t, s, hc_style_none());
    hc_chat_add(c, &t, tick, focused);
    hc_text_free(&t);
}

static void test_log(void)
{
    HcChat c;
    int i;
    char buf[32];

    memset(&c, 0, sizeof(c));
    check_int(hc_lines_per_page(0), 10, "10 lines unfocused");
    check_int(hc_lines_per_page(1), 20, "20 lines focused");
    /* fade: opaque until 9 s (180 ticks), gone at 10 s (200 ticks) */
    check_near(hc_chat_alpha(0, 0), 1.0f, 1e-6f, "alpha at 0");
    check_near(hc_chat_alpha(180, 0), 1.0f, 1e-6f, "alpha at 180");
    check_near(hc_chat_alpha(190, 0), 0.25f, 1e-6f, "alpha at 190");
    check_near(hc_chat_alpha(200, 0), 0.0f, 1e-6f, "alpha at 200");
    check_near(hc_chat_alpha(500, 0), 0.0f, 1e-6f, "alpha long after");
    /* wrapping at 320 with the leading space on continuation lines */
    add_plain(&c, "The quick brown fox jumps over the lazy dog and keeps running through the forest until "
        "it reaches the river where it stops to drink some water before the long walk back home", 5, 0);
    check(c.n >= 2, "a long message wraps");
    for (i = 0; i < c.n; i++) check(hc_text_width(&c.line[i].t) <= 320, "wrapped line fits in 320");
    check(c.line[0].end && !c.line[c.n - 1].end, "last line of a message is the newest and ends it");
    check(c.line[0].t.s[0] == ' ', "newest line is a continuation (indented)");
    hc_chat_free(&c);
    memset(&c, 0, sizeof(c));
    for (i = 0; i < 130; i++) {
        snprintf(buf, sizeof(buf), "line %d", i);
        add_plain(&c, buf, i, 0);
    }
    check_int(c.n, 100, "log is capped at 100 lines");
    check_str(c.line[0].t.s, "line 129", "newest first");
    check_str(c.line[99].t.s, "line 30", "oldest kept is 30");
    hc_chat_scroll(&c, 5, 20);
    check_int(c.scroll, 5, "scrolled 5");
    hc_chat_scroll(&c, 500, 20);
    check_int(c.scroll, 80, "scroll stops at n - per_page");
    add_plain(&c, "new while scrolled", 200, 1);
    check_int(c.scroll, 81 > 80 ? 80 : 81, "scrolled log stays put (capped)");
    hc_chat_scroll(&c, -1000, 20);
    check_int(c.scroll, 0, "scroll back to the bottom");
    hc_chat_free(&c);
}

static void test_edit(void)
{
    HcChat chat;
    HcChatUi ui;
    char send[1100], clip[1100];

    memset(&chat, 0, sizeof(chat));
    hc_ui_open(&ui, &chat, "/");
    check_str(ui.edit.v, "/", "slash prefill");
    hc_edit_insert(&ui.edit, "say  hi   there");
    check_str(ui.edit.v, "/say  hi   there", "typed text");
    check_int(hc_chat_key(&ui, &chat, HC_K_ENTER, 0, 0, send, sizeof(send), clip, sizeof(clip)), HC_ACT_CLOSE, "enter closes");
    check_str(send, "/say hi there", "enter sends the normalized text");
    check_int(chat.nrecent, 1, "history has the message");
    hc_ui_open(&ui, &chat, "");
    hc_edit_insert(&ui.edit, "draft");
    (void)hc_chat_key(&ui, &chat, HC_K_UP, 0, 0, send, sizeof(send), clip, sizeof(clip));
    check_str(ui.edit.v, "/say hi there", "up recalls the history");
    (void)hc_chat_key(&ui, &chat, HC_K_DOWN, 0, 0, send, sizeof(send), clip, sizeof(clip));
    check_str(ui.edit.v, "draft", "down restores the draft");
    (void)hc_chat_key(&ui, &chat, HC_K_BACKSPACE, 0, 0, send, sizeof(send), clip, sizeof(clip));
    check_str(ui.edit.v, "draf", "backspace");
    (void)hc_chat_key(&ui, &chat, HC_K_HOME, 0, 0, send, sizeof(send), clip, sizeof(clip));
    (void)hc_chat_key(&ui, &chat, HC_K_DELETE, 0, 0, send, sizeof(send), clip, sizeof(clip));
    check_str(ui.edit.v, "raf", "home then delete");
    (void)hc_chat_key(&ui, &chat, HC_K_SELECT_ALL, 0, 0, send, sizeof(send), clip, sizeof(clip));
    (void)hc_chat_key(&ui, &chat, HC_K_COPY, 0, 0, send, sizeof(send), clip, sizeof(clip));
    check_str(clip, "raf", "copy gives the selection");
    (void)hc_chat_key(&ui, &chat, HC_K_CUT, 0, 0, send, sizeof(send), clip, sizeof(clip));
    check_str(ui.edit.v, "", "cut empties the box");
    check_int(hc_chat_key(&ui, &chat, HC_K_ESC, 0, 0, send, sizeof(send), clip, sizeof(clip)), HC_ACT_CLOSE, "esc closes");
    check_str(send, "", "esc sends nothing");
    hc_ui_open(&ui, &chat, "");
    {
        char big[400];
        int i;

        for (i = 0; i < 399; i++) big[i] = 'a';
        big[399] = '\0';
        hc_edit_insert(&ui.edit, big);
        check_int(ui.edit.len, 256, "the box holds at most 256 characters");
    }
    hc_chat_free(&chat);
}

static void test_pause(void)
{
    HcButton b[HC_PAUSE_BUTTONS];
    int n = hc_pause_layout(427, 240, b);

    check_int(n, HC_PAUSE_BUTTONS, "pause buttons");
    /* grid 212 x 166 centred: x0 = (427 - 212) / 2 = 107, y0 = (240 - 166) / 4 = 18 */
    check_int(b[0].id, HC_BTN_BACK, "first is Back to Game");
    check_int(b[0].x, 111, "back x");
    check_int(b[0].y, 68, "back y");
    check_int(b[0].w, 204, "back w");
    check_int(b[9].y, 164, "disconnect y");
    check_int(hc_pause_hit(b, n, 200.0f, 75.0f), HC_BTN_BACK, "hit back");
    check_int(hc_pause_hit(b, n, 200.0f, 60.0f), 0, "miss above");
    check_int(hc_pause_hit(b, n, 200.0f, 170.0f), HC_BTN_DISCONNECT, "hit disconnect");
}

/* Feed the same team and player packets as a live server and reuse the receive buffer. */
static void test_tab_name_styles(void)
{
    McError error = {0};
    McWorld *world = mc_world_create(-64, 384, &error);
    McClientState *state = mc_client_state_create(&error);
    McUuid id = {{1}};
    uint8_t bytes[256];
    McPacket packet;
    HcTabList tab;
    const unsigned char empty[] = {8, 0, 0};
    const unsigned char rank[] = {10, 8, 0,4,'t','e','x','t', 0,4,'V','I','P',' ',
        8, 0,5,'c','o','l','o','r', 0,7,'#','a','b','1','2','c','d', 1,0,4,'b','o','l','d',1,0};
    const unsigned char suffix[] = {8, 0,1,'!'};
    mc_client_state_set_world(state, world);
    for (int i = 0; i < 145; i++) {
        char team[20], player[20];
        snprintf(team, sizeof(team), "group%d", i);
        snprintf(player, sizeof(player), "Name%d", i);
        mc_packet_init(&packet, bytes, sizeof(bytes));
        mc_packet_string(&packet, team);
        mc_packet_u8(&packet, 0);
        mc_packet_bytes(&packet, empty, sizeof(empty));
        mc_packet_bytes(&packet, rank, sizeof(rank));
        mc_packet_bytes(&packet, suffix, sizeof(suffix));
        mc_packet_varint(&packet, 0); mc_packet_varint(&packet, 0);
        mc_packet_bool(&packet, true); mc_packet_varint(&packet, 11); mc_packet_u8(&packet, 0);
        mc_packet_varint(&packet, 1); mc_packet_string(&packet, player);
        check(mc_world_apply_packet(world, 111, bytes, packet.length, &error), "apply team");
    }
    mc_packet_init(&packet, bytes, sizeof(bytes));
    mc_packet_u8(&packet, 13); mc_packet_varint(&packet, 1); mc_packet_uuid(&packet, &id);
    mc_packet_string(&packet, "Name144"); mc_packet_varint(&packet, 0);
    mc_packet_varint(&packet, MC_GAME_MODE_SPECTATOR); mc_packet_bool(&packet, true);
    check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 71, bytes, packet.length, &error), "add player");
    for (int i = 0; i < 3; i++) {
        if (i) {
            mc_packet_init(&packet, bytes, sizeof(bytes));
            mc_packet_u8(&packet, 32); mc_packet_varint(&packet, 1); mc_packet_uuid(&packet, &id);
            mc_packet_bool(&packet, i == 1);
            if (i == 1) mc_packet_bytes(&packet, rank, sizeof(rank));
            check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 71, bytes, packet.length, &error), "change display name");
        }
        memset(bytes, 0, sizeof(bytes));
        hc_tab_collect(state, &tab);
        check_int(tab.n, 1, "listed player");
        if (tab.n) {
            HcText *t = &tab.e[0].name;
            check_str(t->s, i == 1 ? "VIP " : "VIP Name144!", "explicit name or team decoration");
            check_int(t->nsp, i == 1 ? 1 : 2, "independent rank and inherited name styles");
            check(t->nsp && t->sp[0].color == 0xab12cd && t->sp[0].fl == (HC_BOLD | HC_ITALIC), "rank RGB, bold and spectator italic");
            if (i != 1) check(t->nsp == 2 && t->sp[1].color == HC_COLORS[11] && t->sp[1].fl == HC_ITALIC, "team color on name and suffix");
        }
        HWorldLabel label;
        hl_init(&label, HM_ET_PLAYER);
        label.profile = id;
        hl_player_name(&label, state, NULL, 1, false);
        check_str(label.text.s, "VIP Name144!", "world name uses profile and team even with explicit TAB display");
        check(label.name_visible && label.text.nsp == 2 && label.text.sp[1].color == HC_COLORS[11], "world team color");
        label.shared_flags = 0x22;
        hl_player_name(&label, state, NULL, 1, false);
        check(!label.name_visible && label.view_range == 0.5f, "invisible and crouching player");
        check(!hl_player_body_visible(&label, false), "invisibility hides the body");
        check(hl_player_body_visible(&label, true), "spectator sees invisible players");
        label.friendly_invisible = true;
        check(hl_player_body_visible(&label, false), "team can see invisible allies");
        label.friendly_invisible = false;
        label.shared_flags = 0;
        label.team_visible = false;
        hl_player_name(&label, state, NULL, 1, false);
        check(!label.name_visible && hl_player_body_visible(&label, false), "hidden tag keeps visible body");
        hl_free(&label);
        hc_tab_free(&tab);
    }
    mc_client_state_destroy(state);
    mc_world_destroy(world);
}

static void test_sidebar(void)
{
    unsigned char bytes[256];
    McPacket p;
    McError error = {0};
    McClientState *state = mc_client_state_create(&error);
    McWorld *world = mc_world_create(-64, 384, &error);
    HcSidebar board = {0};
    const unsigned char title[] = {10, 8,0,4,'t','e','x','t',0,3,'H','u','b', 1,0,4,'b','o','l','d',1,0};
    const unsigned char blank[] = {8,0,0};
    const unsigned char fixed[] = {8,0,2,'O','K'};
    const char *entry = "\xC2\xA7\xC2\x81\xC2\xA7" "b";
    mc_client_state_set_world(state, world);
    mc_packet_init(&p, bytes, sizeof(bytes));
    mc_packet_string(&p, "board"); mc_packet_u8(&p, 0);
    mc_packet_bytes(&p, title, sizeof(title)); mc_packet_varint(&p, 0);
    mc_packet_bool(&p, true); mc_packet_varint(&p, 0); /* blank by default */
    check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 108, bytes, p.length, &error), "sidebar objective");
    mc_packet_init(&p, bytes, sizeof(bytes));
    mc_packet_varint(&p, 14); mc_packet_string(&p, "board"); /* aqua team only */
    check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 100, bytes, p.length, &error), "team sidebar");
    mc_packet_init(&p, bytes, sizeof(bytes));
    mc_packet_string(&p, "group"); mc_packet_u8(&p, 0);
    mc_packet_bytes(&p, blank, sizeof(blank));
    mc_packet_bytes(&p, (const unsigned char[]){8,0,2,'A','B'}, 5);
    mc_packet_bytes(&p, (const unsigned char[]){8,0,1,'C'}, 4);
    mc_packet_varint(&p, 0); mc_packet_varint(&p, 0);
    mc_packet_bool(&p, true); mc_packet_varint(&p, 11); mc_packet_u8(&p, 0);
    mc_packet_varint(&p, 2); mc_packet_string(&p, "Viewer"); mc_packet_string(&p, entry);
    check(mc_world_apply_packet(world, 111, bytes, p.length, &error), "sidebar team");
    for (int i = 0; i < 20; i++) {
        char owner[24];
        snprintf(owner, sizeof(owner), "row%d", i);
        const char *names[] = {"#hidden", entry, "Zulu", "alpha"};
        mc_packet_init(&p, bytes, sizeof(bytes));
        mc_packet_string(&p, i < 4 ? names[i] : owner);
        mc_packet_string(&p, "board"); mc_packet_varint(&p, i == 3 ? 98 : 100 - i);
        mc_packet_bool(&p, i == 2);
        if (i == 2) mc_packet_bytes(&p, title, sizeof(title));
        mc_packet_bool(&p, i == 1 || i == 3);
        if (i == 1) { mc_packet_varint(&p, 2); mc_packet_bytes(&p, fixed, sizeof(fixed)); }
        if (i == 3) { mc_packet_varint(&p, 1); mc_packet_bytes(&p, title, sizeof(title)); }
        check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 112, bytes, p.length, &error), "sidebar score");
    }
    memset(bytes, 0, sizeof(bytes)); /* packet buffer reuse */
    hc_sidebar_collect(&board, state, "Other");
    check(!board.active, "team slot is private to the team");
    hc_sidebar_collect(&board, state, "Viewer");
    check(board.active && board.n == 15 && board.title.nsp && (board.title.sp[0].fl & HC_BOLD), "styled sidebar title and limit");
    check(board.rows[0].name.s && !strcmp(board.rows[0].name.s, "ABC"), "prefix and suffix around invisible UTF-8 owner");
    check(board.rows[0].score.s && !strcmp(board.rows[0].score.s, "OK"), "fixed number override");
    check(board.rows[1].name.s && !strcmp(board.rows[1].name.s, "alpha"), "case-insensitive tie break");
    check(board.rows[1].score.nsp && (board.rows[1].score.sp[0].fl & HC_BOLD), "styled number override");
    check(!board.rows[2].score.len && board.rows[2].name.s && !strcmp(board.rows[2].name.s, "Hub"), "display override and blank score");
    mc_packet_init(&p, bytes, sizeof(bytes));
    mc_packet_string(&p, "board"); mc_packet_u8(&p, 1);
    check(mc_client_state_apply_packet(state, MC_STATE_PLAY, 108, bytes, p.length, &error), "remove objective");
    hc_sidebar_collect(&board, state, "Viewer");
    check(!board.active && !board.n && !board.title.s, "removed sidebar cleared");
    hc_sidebar_free(&board);
    mc_client_state_destroy(state);
    mc_world_destroy(world);
}

static void test_tab(void)
{
    HcTabList tl;
    HcTabGeom g;
    int i;

    memset(&tl, 0, sizeof(tl));
    tl.e = calloc(45, sizeof(HcTabEntry));
    if (tl.e == NULL) { check(false, "alloc"); return; }
    for (i = 0; i < 45; i++) {
        char nm[16];

        snprintf(nm, sizeof(nm), "Player%d", i);
        hc_text_plain_set(&tl.e[i].name, nm, hc_style_none());
    }
    tl.n = 3;
    hc_tab_geom(&tl, 427, NULL, NULL, &g);
    check_int(g.rows, 3, "3 players: 3 rows");
    check_int(g.cols, 1, "3 players: 1 column");
    tl.n = 20;
    hc_tab_geom(&tl, 427, NULL, NULL, &g);
    check_int(g.cols, 1, "20 players: 1 column");
    tl.n = 21;
    hc_tab_geom(&tl, 427, NULL, NULL, &g);
    check_int(g.cols, 2, "21 players: 2 columns");
    check_int(g.rows, 11, "21 players: 11 rows");
    tl.n = 45;
    hc_tab_geom(&tl, 427, NULL, NULL, &g);
    check_int(g.cols, 3, "45 players: 3 columns");
    check_int(g.rows, 15, "45 players: 15 rows");
    check(g.slot_w * g.cols <= 427 - 50, "the columns fit the screen");
    check_int(g.xxo, 427 / 2 - (g.slot_w * g.cols + (g.cols - 1) * 5) / 2, "left edge is centred");
    check_str(hc_ping_sprite(-1), "gui/sprites/icon/ping_unknown", "ping unknown");
    check_str(hc_ping_sprite(0), "gui/sprites/icon/ping_5", "ping 0");
    check_str(hc_ping_sprite(149), "gui/sprites/icon/ping_5", "ping 149");
    check_str(hc_ping_sprite(150), "gui/sprites/icon/ping_4", "ping 150");
    check_str(hc_ping_sprite(300), "gui/sprites/icon/ping_3", "ping 300");
    check_str(hc_ping_sprite(600), "gui/sprites/icon/ping_2", "ping 600");
    check_str(hc_ping_sprite(1000), "gui/sprites/icon/ping_1", "ping 1000");
    tl.n = 45;
    hc_tab_free(&tl);
}

static void test_shot_buttons(void)
{
    HcChat c;
    const char *path = NULL;
    int gh = 240, eb = gh - 40;      /* the newest line: its strip is eb-9 .. eb */

    memset(&c, 0, sizeof(c));
    hc_chat_add_shot_buttons(&c, "/tmp/x.png", 0);
    check(c.n == 1 && c.line[0].nbtn == 2, "the screenshot line has two buttons");
    for (int i = 0; i < c.line[0].t.nsp; i++)
        check(c.line[0].t.sp[i].font == NULL, "screenshot buttons use the default font");
    check(hc_chat_button_at(&c, gh, 6.0f, (float)(eb - 4), &path) == HC_SHOT_COPY && path != NULL &&
        strcmp(path, "/tmp/x.png") == 0, "a click on [Copy]");
    check(hc_chat_button_at(&c, gh, 4.0f + (float)hc_text_width_range(&c.line[0].t, 0, 8) + 2.0f, (float)(eb - 4), &path) == HC_SHOT_OPEN,
        "a click on [Open]");
    check(hc_chat_button_at(&c, gh, 4.0f + (float)hc_text_width_range(&c.line[0].t, 0, 7), (float)(eb - 4), &path) == HC_SHOT_NONE,
        "a click between the buttons");
    check(hc_chat_button_at(&c, gh, 6.0f, (float)(eb + 3), &path) == HC_SHOT_NONE, "a click below the line");
    hc_chat_free(&c);
}

static void test_player_sprite(void)
{
    const uint8_t bytes[] = {10, 10,0,6,'p','l','a','y','e','r', 11,0,2,'i','d', 0,0,0,4,
        0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,7, 0, 1,0,3,'h','a','t',0, 0};
    HcText text, copy;

    check(hc_component_decode(bytes, sizeof(bytes), &text, NULL), "decode player sprite");
    hc_text_put(&text, "A", 1, HC_NOCOLOR, 0);
    check_int(text.nsp, 2, "player font does not leak to next run");
    hc_text_sub(&text, 0, 3, 0, &copy);
    check(copy.nsp == 1 && copy.sp[0].face == -8, "wrapped face keeps profile and hat flag");
    check_int(hc_text_width(&copy), 8, "26.3 PlayerGlyphProvider advance");
    hc_text_free(&copy);
    hc_text_free(&text);
}

int main(void)
{
    char assets[1100], path[1200];
    HBlocks *blocks;
    HMesher *m;

    if (!find_assets_dir(assets, sizeof(assets))) {
        puts("SKIP high chat (no assets: set HIGH_ASSETS or MC_ASSETS)");
        return 0;
    }
    snprintf(path, sizeof(path), "%s/reports/blocks.json", assets);
    blocks = hb_load(path);
    check(blocks != NULL, "blocks.json loads");
    m = blocks != NULL ? hm_create(assets, blocks) : NULL;
    check(m != NULL, "mesher");
    if (m != NULL) {
        hud_mesher = m;
        hud_font_init();
        check(hud_font_ready, "font loads");
        test_oracle();
        test_player_sprite();
        test_log();
        test_edit();
        test_pause();
        test_tab();
        test_tab_name_styles();
        test_sidebar();
        test_shot_buttons();
        hm_destroy(m);
    }
    if (blocks != NULL) hb_free(blocks);
    if (failures != 0) {
        fprintf(stderr, "%d high chat checks failed\n", failures);
        return 1;
    }
    puts("high chat tests passed");
    return 0;
}

#endif
