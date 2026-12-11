/* MEDIUM client state (chat, hud, tab list, scoreboard, boss bars,
 * advancements, recipes, statistics, maps, commands, links, resource packs).
 *
 * Part 1 replays the traces of tests/fixtures/state (written by
 * tools/state_oracle, which runs Mojang's 26.3 code headless; format "mcstate
 * 1"): recv/cfg lines feed packets to a McClientState (team packets also to a
 * McWorld, whose entity layer owns the teams), action lines call the public
 * actions, "out"/"no_out" lines state the serverbound packets, and "dump"
 * blocks compare mc_client_state_dump line by line.
 *
 * Part 2 holds hand-derived checks of what the traces cannot show: the Hud
 * timers (ticks), the boss bar lerp (the clock is injected), refusals and the
 * state of rejected packets.
 *
 * MC_TRACE_DIR overrides tests/fixtures/state; MC_TRACE_EXPECT=<n> fails
 * unless exactly n traces were replayed. */

#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !MC_MEDIUM_AVAILABLE

int main(void)
{
    puts("SKIP medium state (MEDIUM unavailable on this target)");
    return 0;
}

#else

#define LINE_MAX_SIZE (1U << 20)

static int failures;

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
            failures++; \
        } \
    } while (0)

/* ---- helpers ---- */

typedef struct {
    int32_t id;
    unsigned char *data;
    size_t size;
} Sent;

typedef struct {
    Sent items[64];
    size_t count, checked;
} Outbox;

static void outbox_clear(Outbox *box)
{
    for (size_t i = 0U; i < box->count; i++) free(box->items[i].data);
    box->count = 0U;
    box->checked = 0U;
}

static void capture(void *userdata, int32_t packet_id, const unsigned char *payload,
    size_t size)
{
    Outbox *box = userdata;
    if (box->count == 64U) return;
    Sent *item = &box->items[box->count++];
    item->id = packet_id;
    item->size = size;
    item->data = malloc(size + 1U);
    if (item->data != NULL && size != 0U) memcpy(item->data, payload, size);
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* "-" is the empty payload */
static unsigned char *parse_hex(const char *text, size_t *size)
{
    *size = 0U;
    if (strcmp(text, "-") == 0) return calloc(1U, 1U);
    const size_t length = strlen(text);
    if (length % 2U != 0U) return NULL;
    unsigned char *data = malloc(length / 2U + 1U);
    if (data == NULL) return NULL;
    for (size_t i = 0U; i < length / 2U; i++) {
        const int high = hex_digit(text[i * 2U]), low = hex_digit(text[i * 2U + 1U]);
        if (high < 0 || low < 0) { free(data); return NULL; }
        data[i] = (unsigned char)(high * 16 + low);
    }
    *size = length / 2U;
    return data;
}

static char *hex_text(const unsigned char *data, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    char *text = malloc(size * 2U + 2U);
    if (text == NULL) return NULL;
    for (size_t i = 0U; i < size; i++) {
        text[i * 2U] = digits[data[i] >> 4U];
        text[i * 2U + 1U] = digits[data[i] & 15U];
    }
    if (size == 0U) { text[0] = '-'; text[1] = '\0'; return text; }
    text[size * 2U] = '\0';
    return text;
}

/* ---- trace replay ---- */

typedef struct {
    McClientState *state;
    McWorld *world;
    Outbox box;
    const char *name;
    int line;
    bool failed;
} Replay;

static void fail(Replay *replay, const char *message)
{
    fprintf(stderr, "FAIL %s:%d: %s\n", replay->name, replay->line, message);
    replay->failed = true;
}

static void settle(Replay *replay)
{
    if (replay->box.checked != replay->box.count) fail(replay, "unchecked serverbound packet");
    outbox_clear(&replay->box);
}

static char *next_token(char **cursor)
{
    char *start = *cursor;
    while (*start == ' ') start++;
    if (*start == '\0') return NULL;
    char *end = start;
    while (*end != '\0' && *end != ' ') end++;
    if (*end != '\0') *end++ = '\0';
    *cursor = end;
    return start;
}

static void replay_packet(Replay *replay, McState connection, char *rest)
{
    char *id_text = next_token(&rest), *hex = next_token(&rest);
    size_t size = 0U;
    unsigned char *payload = hex != NULL ? parse_hex(hex, &size) : NULL;
    if (id_text == NULL || payload == NULL) { fail(replay, "bad packet line"); free(payload); return; }
    const int32_t id = (int32_t)strtol(id_text, NULL, 10);
    McError error = {0};
    if (!mc_client_state_apply_packet(replay->state, connection, id, payload, size, &error)) {
        fail(replay, "packet rejected");
    }
    if (connection == MC_STATE_PLAY && id == 111) {
        McError world_error = {0};
        (void)mc_world_apply_packet(replay->world, id, payload, size, &world_error);
    }
    free(payload);
}

static void replay_dump(Replay *replay, const char *section, FILE *file, char *line)
{
    const size_t need = mc_client_state_dump(replay->state, section, NULL, 0U);
    char *actual = malloc(need + 1U);
    if (actual == NULL) { fail(replay, "out of memory"); return; }
    (void)mc_client_state_dump(replay->state, section, actual, need + 1U);
    size_t position = 0U;
    while (fgets(line, (int)LINE_MAX_SIZE, file) != NULL) {
        replay->line++;
        size_t length = strlen(line);
        if (length != 0U && line[length - 1U] == '\n') line[--length] = '\0';
        if (strcmp(line, "end") == 0) {
            if (position != need) {
                char message[512];
                (void)snprintf(message, sizeof(message), "dump %s has extra output: %.200s",
                    section, actual + position);
                fail(replay, message);
            }
            free(actual);
            return;
        }
        const size_t have = strcspn(actual + position, "\n");
        if (have != length || memcmp(actual + position, line, length) != 0) {
            char message[1024];
            (void)snprintf(message, sizeof(message), "dump %s\n  expected: %.300s\n  actual:   %.*s",
                section, line, (int)(have < 300U ? have : 300U), actual + position);
            fail(replay, message);
            free(actual);
            return;
        }
        position += have + 1U;
    }
    fail(replay, "dump without end");
    free(actual);
}

static bool replay_file(const char *path, const char *name)
{
    FILE *file = fopen(path, "rb");
    char *line = malloc(LINE_MAX_SIZE);
    Replay replay = {0};
    replay.name = name;
    if (file == NULL || line == NULL) { fprintf(stderr, "FAIL cannot read %s\n", path); free(line); if (file) fclose(file); return false; }
    McError error = {0};
    replay.state = mc_client_state_create(&error);
    replay.world = mc_world_create(-64, 384, &error);
    if (replay.state == NULL || replay.world == NULL) { fprintf(stderr, "FAIL create\n"); return false; }
    mc_client_state_set_world(replay.state, replay.world);
    mc_client_state_set_sender(replay.state, capture, &replay.box);
    bool header = false;
    while (!replay.failed && fgets(line, (int)LINE_MAX_SIZE, file) != NULL) {
        replay.line++;
        size_t length = strlen(line);
        if (length != 0U && line[length - 1U] == '\n') line[--length] = '\0';
        if (length == 0U || line[0] == '#') continue;
        char *rest = line;
        const char *word = next_token(&rest);
        if (word == NULL) continue;
        if (!header) {
            if (strcmp(word, "mcstate") != 0) fail(&replay, "missing mcstate header");
            header = true;
            continue;
        }
        if (strcmp(word, "no_out") == 0) {
            if (replay.box.count != 0U) fail(&replay, "unexpected serverbound packet");
            continue;
        }
        if (strcmp(word, "out") == 0) {
            char *id_text = next_token(&rest), *hex = next_token(&rest);
            if (replay.box.checked >= replay.box.count || id_text == NULL || hex == NULL) {
                fail(&replay, "expected serverbound packet missing");
                continue;
            }
            const Sent *sent = &replay.box.items[replay.box.checked++];
            char *actual = hex_text(sent->data, sent->size);
            if (sent->id != (int32_t)strtol(id_text, NULL, 10) || actual == NULL || strcmp(actual, hex) != 0) {
                char message[1024];
                (void)snprintf(message, sizeof(message), "serverbound packet\n  expected: %s %.300s\n  actual:   %d %.300s",
                    id_text, hex, (int)sent->id, actual != NULL ? actual : "?");
                fail(&replay, message);
            }
            free(actual);
            continue;
        }
        settle(&replay);
        if (strcmp(word, "time") == 0) {
            mc_client_state_set_time_ms(replay.state, (int64_t)strtoll(next_token(&rest), NULL, 10));
        } else if (strcmp(word, "cfg") == 0) {
            replay_packet(&replay, MC_STATE_CONFIGURATION, rest);
        } else if (strcmp(word, "recv") == 0) {
            replay_packet(&replay, MC_STATE_PLAY, rest);
        } else if (strcmp(word, "dump") == 0) {
            char *section = next_token(&rest);
            if (section != NULL) replay_dump(&replay, section, file, line);
        } else if (strcmp(word, "send_chat") == 0 || strcmp(word, "send_command") == 0
            || strcmp(word, "send_input") == 0) {
            const int64_t epoch = (int64_t)strtoll(next_token(&rest), NULL, 10);
            const int64_t salt = (int64_t)strtoll(next_token(&rest), NULL, 10);
            size_t size = 0U;
            unsigned char *text = parse_hex(next_token(&rest), &size);
            if (text == NULL) { fail(&replay, "bad text"); continue; }
            text[size] = '\0';
            McError send_error = {0};
            const char *kind = word + 5;
            const bool ok = kind[0] == 'c' && kind[1] == 'h'
                ? mc_client_state_send_chat(replay.state, (const char *)text, epoch, salt, &send_error)
                : kind[0] == 'c'
                ? mc_client_state_send_command(replay.state, (const char *)text, epoch, salt, &send_error)
                : mc_client_state_send_chat_input(replay.state, (const char *)text, epoch, salt, &send_error);
            if (!ok) fail(&replay, "send refused");
            free(text);
        } else if (strcmp(word, "parse") == 0) {
            size_t size = 0U;
            unsigned char *text = parse_hex(next_token(&rest), &size);
            const char *valid_text = next_token(&rest), *signable_text = next_token(&rest);
            bool valid = false, signable = false;
            if (text == NULL || valid_text == NULL || signable_text == NULL) { fail(&replay, "bad parse line"); free(text); continue; }
            text[size] = '\0';
            (void)mc_client_state_command_parse(replay.state, (const char *)text, &valid, &signable);
            if (valid != (valid_text[0] == '1') || signable != (signable_text[0] == '1')) {
                char message[512];
                (void)snprintf(message, sizeof(message), "parse \"%s\": expected %s %s, got %d %d",
                    (const char *)text, valid_text, signable_text, valid ? 1 : 0, signable ? 1 : 0);
                fail(&replay, message);
            }
            free(text);
        } else if (strcmp(word, "suggest") == 0) {
            size_t size = 0U;
            unsigned char *text = parse_hex(next_token(&rest), &size);
            if (text == NULL) { fail(&replay, "bad text"); continue; }
            text[size] = '\0';
            int32_t id = 0;
            if (!mc_client_state_request_suggestions(replay.state, (const char *)text, &id, &error)) fail(&replay, "request refused");
            free(text);
        } else if (strcmp(word, "request_stats") == 0) {
            if (!mc_client_state_request_stats(replay.state, &error)) fail(&replay, "request refused");
        } else if (strcmp(word, "resource_pack") == 0) {
            size_t size = 0U;
            unsigned char *id = parse_hex(next_token(&rest), &size);
            const int32_t action = (int32_t)strtol(next_token(&rest), NULL, 10);
            McUuid uuid;
            if (id == NULL || size != 16U) { fail(&replay, "bad uuid"); free(id); continue; }
            memcpy(uuid.bytes, id, 16U);
            if (!mc_client_state_resource_pack_respond(replay.state, &uuid, action, &error)) fail(&replay, "respond refused");
            free(id);
        } else if (strcmp(word, "open_tab") == 0) {
            size_t size = 0U;
            const char *hex = next_token(&rest);
            unsigned char *text = hex != NULL ? parse_hex(hex, &size) : NULL;
            if (text == NULL) { fail(&replay, "bad tab"); continue; }
            text[size] = '\0';
            if (!mc_client_state_open_advancement_tab(replay.state, size == 0U ? NULL : (const char *)text, &error)) fail(&replay, "open refused");
            free(text);
        } else if (strcmp(word, "recipe_settings") == 0) {
            const int32_t book = (int32_t)strtol(next_token(&rest), NULL, 10);
            const bool open = next_token(&rest)[0] == '1';
            const bool filtering = next_token(&rest)[0] == '1';
            if (!mc_client_state_recipe_book_set_settings(replay.state, book, open, filtering, &error)) fail(&replay, "settings refused");
        } else if (strcmp(word, "recipe_seen") == 0) {
            if (!mc_client_state_recipe_book_seen(replay.state, (int32_t)strtol(next_token(&rest), NULL, 10), &error)) fail(&replay, "seen refused");
        } else {
            char message[128];
            (void)snprintf(message, sizeof(message), "unknown directive %s", word);
            fail(&replay, message);
        }
    }
    if (!replay.failed) settle(&replay);
    const bool ok = !replay.failed && header;
    outbox_clear(&replay.box);
    mc_client_state_destroy(replay.state);
    mc_world_destroy(replay.world);
    free(line);
    fclose(file);
    return ok;
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static int run_traces(void)
{
    const char *directory = getenv("MC_TRACE_DIR");
    if (directory == NULL || directory[0] == '\0') directory = "tests/fixtures/state";
    DIR *dir = opendir(directory);
    if (dir == NULL) { fprintf(stderr, "FAIL cannot open %s\n", directory); return 1; }
    char *names[256];
    size_t count = 0U;
    for (const struct dirent *entry = readdir(dir); entry != NULL && count < 256U; entry = readdir(dir)) {
        const size_t length = strlen(entry->d_name);
        if (length > 6U && strcmp(entry->d_name + length - 6U, ".trace") == 0) {
            names[count] = malloc(length + 1U);
            if (names[count] != NULL) memcpy(names[count++], entry->d_name, length + 1U);
        }
    }
    closedir(dir);
    qsort(names, count, sizeof(names[0]), compare_names);
    int bad = 0;
    for (size_t i = 0U; i < count; i++) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s", directory, names[i]);
        if (!replay_file(path, names[i])) bad++;
        free(names[i]);
    }
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (count == 0U || (expect != NULL && expect[0] != '\0' && (size_t)strtoul(expect, NULL, 10) != count)) {
        fprintf(stderr, "FAIL replayed %u traces\n", (unsigned)count);
        bad++;
    }
    printf("medium state traces: %u replayed, %d failed\n", (unsigned)count, bad);
    return bad;
}

/* ---- hand-derived checks ---- */

typedef struct {
    unsigned char data[4096];
    size_t size;
} Pkt;

static void put(Pkt *p, const void *data, size_t size)
{
    memcpy(p->data + p->size, data, size);
    p->size += size;
}

static void put_byte(Pkt *p, unsigned value) { p->data[p->size++] = (unsigned char)value; }

static void put_varint(Pkt *p, uint32_t value)
{
    while (value >= 0x80U) { put_byte(p, (value & 0x7FU) | 0x80U); value >>= 7U; }
    put_byte(p, value);
}

static void put_i32(Pkt *p, int32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) put_byte(p, (unsigned)((uint32_t)value >> (unsigned)shift) & 0xFFU);
}

static void put_float(Pkt *p, float value)
{
    uint32_t bits = 0U;
    memcpy(&bits, &value, 4U);
    put_i32(p, (int32_t)bits);
}

/* a network NBT string component */
static void put_text(Pkt *p, const char *text)
{
    const size_t length = strlen(text);
    put_byte(p, 8U);
    put_byte(p, (unsigned)(length >> 8U));
    put_byte(p, (unsigned)(length & 0xFFU));
    put(p, text, length);
}

static bool apply(McClientState *state, int32_t id, const Pkt *p)
{
    McError error = {0};
    return mc_client_state_apply_packet(state, MC_STATE_PLAY, id, p->data, p->size, &error);
}

static void test_hud(void)
{
    McError error = {0};
    McClientState *state = mc_client_state_create(&error);
    Pkt p = {0};
    const char *text = NULL;
    int32_t left = 0;
    CHECK(state != NULL);
    put_text(&p, "bar");
    CHECK(apply(state, 89, &p));                                 /* set_action_bar_text */
    CHECK(mc_client_state_overlay(state, &text, &left) && strcmp(text, "bar") == 0 && left == 60);
    for (int i = 0; i < 59; i++) mc_client_state_tick(state);
    CHECK(mc_client_state_overlay(state, &text, &left) && left == 1);
    mc_client_state_tick(state);
    CHECK(!mc_client_state_overlay(state, &text, &left));
    /* title: shown for fadeIn + stay + fadeOut (10 + 70 + 20) ticks */
    p.size = 0U; put_text(&p, "T");
    CHECK(apply(state, 116, &p));
    McTitleState title;
    mc_client_state_title(state, &title);
    CHECK(title.title != NULL && strcmp(title.title, "T") == 0 && title.ticks_left == 100);
    p.size = 0U; put_text(&p, "S");
    CHECK(apply(state, 114, &p));
    p.size = 0U; put_i32(&p, 5); put_i32(&p, 6); put_i32(&p, 7);
    CHECK(apply(state, 117, &p));                                /* set_titles_animation */
    mc_client_state_title(state, &title);
    CHECK(title.ticks_left == 18 && title.fade_in == 5 && title.stay == 6 && title.fade_out == 7);
    for (int i = 0; i < 17; i++) mc_client_state_tick(state);
    mc_client_state_title(state, &title);
    CHECK(title.title != NULL && title.subtitle != NULL && title.ticks_left == 1);
    mc_client_state_tick(state);
    mc_client_state_title(state, &title);
    CHECK(title.title == NULL && title.subtitle == NULL);
    /* clear_titles with reset restores the defaults */
    p.size = 0U; put_byte(&p, 1U);
    CHECK(apply(state, 14, &p));
    mc_client_state_title(state, &title);
    CHECK(title.fade_in == 10 && title.stay == 70 && title.fade_out == 20);
    /* a truncated packet is rejected and changes nothing */
    p.size = 0U; put_byte(&p, 8U);
    CHECK(!apply(state, 89, &p));
    mc_client_state_destroy(state);
}

static void boss_add(Pkt *p, unsigned id, const char *name, float progress)
{
    p->size = 0U;
    for (int i = 0; i < 15; i++) put_byte(p, 0U);
    put_byte(p, id);
    put_varint(p, 0U);
    put_text(p, name);
    put_float(p, progress);
    put_varint(p, 2U);
    put_varint(p, 0U);
    put_byte(p, 0U);
}

static void test_boss_lerp(void)
{
    McError error = {0};
    McClientState *state = mc_client_state_create(&error);
    Pkt p = {0};
    mc_client_state_set_time_ms(state, 1000);
    boss_add(&p, 1U, "B", 0.0F);
    CHECK(apply(state, 9, &p));
    CHECK(mc_client_state_boss_bar_count(state) == 1U);
    /* update_progress to 1.0 at t = 1000: LerpingBossEvent.setProgress */
    p.size = 0U;
    for (int i = 0; i < 15; i++) put_byte(&p, 0U);
    put_byte(&p, 1U);
    put_varint(&p, 2U);
    put_float(&p, 1.0F);
    CHECK(apply(state, 9, &p));
    McBossBar bar;
    CHECK(mc_client_state_boss_bar_at(state, 0U, &bar) && bar.progress == 1.0F);
    CHECK(mc_client_state_boss_bar_progress(state, 0U) == 0.0F);
    mc_client_state_set_time_ms(state, 1050);
    CHECK(mc_client_state_boss_bar_progress(state, 0U) == 0.5F);
    mc_client_state_set_time_ms(state, 1100);
    CHECK(mc_client_state_boss_bar_progress(state, 0U) == 1.0F);
    mc_client_state_set_time_ms(state, 5000);
    CHECK(mc_client_state_boss_bar_progress(state, 0U) == 1.0F);
    /* a second update starts from the current lerped value */
    mc_client_state_set_time_ms(state, 5000);
    p.size = 0U;
    for (int i = 0; i < 15; i++) put_byte(&p, 0U);
    put_byte(&p, 1U);
    put_varint(&p, 2U);
    put_float(&p, 0.0F);
    CHECK(apply(state, 9, &p));
    mc_client_state_set_time_ms(state, 5050);
    CHECK(mc_client_state_boss_bar_progress(state, 0U) == 0.5F);
    /* an unknown id is ignored, as BossHealthOverlay does */
    p.size = 0U;
    for (int i = 0; i < 15; i++) put_byte(&p, 0U);
    put_byte(&p, 9U);
    put_varint(&p, 1U);
    CHECK(apply(state, 9, &p));
    CHECK(mc_client_state_boss_bar_count(state) == 1U);
    mc_client_state_destroy(state);
}

/* CoralMC switches backends with start_configuration on the live socket.
 * Its next TAB header and action bar can arrive before the PLAY login. */
static void test_hud_mode_switch(void)
{
    McError error = {0};
    McClientState *state = mc_client_state_create(&error);
    McTitleState title;
    const char *header, *footer, *overlay;
    Pkt p = {0}, login = {0};
    put_i32(&login, 7);                 /* entity id */
    put_byte(&login, 0); put_varint(&login, 0);  /* hardcore, level keys */
    put_varint(&login, 20); put_varint(&login, 8); put_varint(&login, 8);
    put_byte(&login, 0); put_byte(&login, 1); put_byte(&login, 0);
    Pkt spawn = {0};
    put_varint(&spawn, 0); put_varint(&spawn, 19); put(&spawn, "minecraft:overworld", 19);
    put_i32(&spawn, 0); put_i32(&spawn, 0);       /* seed */
    put_varint(&spawn, 0); put_varint(&spawn, 0); /* current/previous game mode */
    put_byte(&spawn, 0); put_byte(&spawn, 0); put_byte(&spawn, 0);
    put_varint(&spawn, 0); put_varint(&spawn, 63);
    put(&login, spawn.data, spawn.size); put_byte(&login, 0); put_byte(&login, 0);
    CHECK(apply(state, 50, &login));

    boss_add(&p, 1U, "old A", 0.3F); CHECK(apply(state, 9, &p));
    boss_add(&p, 2U, "old B", 0.6F); CHECK(apply(state, 9, &p));
    p.size = 0; put_text(&p, "old"); CHECK(apply(state, 89, &p));
    CHECK(apply(state, 114, &p)); CHECK(apply(state, 116, &p));
    put_text(&p, "footer"); CHECK(apply(state, 125, &p));
    p.size = 0; put_i32(&p, 0); put_i32(&p, 600); put_i32(&p, 0);
    CHECK(apply(state, 117, &p));
    p.size = 0; put_byte(&p, 1); put_varint(&p, 1);
    put(&p, (unsigned char[16]){1}, 16); put_varint(&p, 4); put(&p, "Alex", 4); put_varint(&p, 0);
    CHECK(apply(state, 71, &p));
    p.size = 0; put_varint(&p, 1); put(&p, "o", 1); put_byte(&p, 0);
    put_text(&p, "Objective"); put_varint(&p, 0); put_byte(&p, 0);
    CHECK(apply(state, 108, &p));
    p.size = 0; put_varint(&p, 1); put_varint(&p, 1); put(&p, "o", 1);
    CHECK(apply(state, 100, &p));

    put_byte(&spawn, 3); CHECK(apply(state, 84, &spawn)); /* an ordinary respawn */
    CHECK(!apply(state, 120, &p));                       /* malformed switch */
    CHECK(mc_client_state_boss_bar_count(state) == 2);
    mc_client_state_title(state, &title);
    CHECK(title.ticks_left == 600 && title.subtitle != NULL);

    p.size = 0; CHECK(apply(state, 120, &p));
    CHECK(mc_client_state_boss_bar_count(state) == 0);
    CHECK(!mc_client_state_overlay(state, NULL, NULL));
    mc_client_state_title(state, &title);
    CHECK(!title.title && !title.subtitle && title.ticks_left == 0);
    CHECK(title.fade_in == 10 && title.stay == 70 && title.fade_out == 20);
    mc_client_state_tab_header_footer(state, &header, &footer);
    CHECK(!header && !footer && mc_client_state_player_count(state) == 0);
    CHECK(!mc_client_state_display_slot(state, 1) && mc_client_state_objective_count(state) == 0);
    CHECK(mc_client_state_apply_packet(state, MC_STATE_CONFIGURATION, 3, NULL, 0, &error));

    put_text(&p, "new"); put_byte(&p, 1); CHECK(apply(state, 124, &p)); /* overlay system_chat */
    p.size = 0; put_text(&p, "new header"); put_text(&p, "new footer"); CHECK(apply(state, 125, &p));
    boss_add(&p, 1U, "new A", 1.0F); CHECK(apply(state, 9, &p));
    CHECK(apply(state, 50, &login));
    mc_client_state_tab_header_footer(state, &header, &footer);
    CHECK(header && strcmp(header, "new header") == 0 && footer && strcmp(footer, "new footer") == 0);
    CHECK(mc_client_state_overlay(state, &overlay, NULL) && strcmp(overlay, "new") == 0);
    McBossBar bar;
    CHECK(mc_client_state_boss_bar_count(state) == 1 && mc_client_state_boss_bar_at(state, 0, &bar)
        && strcmp(bar.name, "new A") == 0);
    p.size = 0; put_text(&p, "new title"); CHECK(apply(state, 116, &p));
    mc_client_state_title(state, &title);
    CHECK(title.ticks_left == 100 && !title.subtitle);
    mc_client_state_destroy(state);
}

/* the player_info (71) wire layout of the 26.3 protocol, as the state oracle
 * encodes it with the Mojang codecs: uuid, then the flagged fields in the
 * order add player, chat session, game mode, listed, latency, display name,
 * list order (a varint, it may be negative) and show hat (a boolean). */
static void test_player_info(void)
{
    McError error = {0};
    McClientState *state = mc_client_state_create(&error);
    Pkt p = {0};
    unsigned char uuid_bytes[16];
    McUuid id;
    McPlayerEntry entry;

    CHECK(state != NULL);
    for (int i = 0; i < 16; i++) uuid_bytes[i] = (unsigned char)(0x30 + i);
    memcpy(&id, uuid_bytes, sizeof(id));

    /* a full add: every flag set, like the oracle's four-player scenario */
    p.size = 0U;
    put_byte(&p, 0xFFU);
    put_varint(&p, 1U);
    put(&p, uuid_bytes, 16U);
    put_varint(&p, 5U); put(&p, "Steve", 5U);
    put_varint(&p, 0U);                      /* no properties */
    put_byte(&p, 0U);                        /* no chat session */
    put_varint(&p, 1U);                      /* creative */
    put_varint(&p, 1U);                      /* listed */
    put_varint(&p, 42U);                     /* latency */
    put_byte(&p, 0U);                        /* no display name */
    put_varint(&p, 5U);                      /* list order */
    put_byte(&p, 0U);                        /* show hat off */
    CHECK(apply(state, 71, &p));
    CHECK(mc_client_state_player_by_id(state, &id, &entry));
    CHECK(entry.name != NULL && strcmp(entry.name, "Steve") == 0);
    CHECK(entry.game_mode == 1 && entry.latency == 42 && entry.listed);
    CHECK(entry.list_order == 5 && !entry.show_hat);
    CHECK(!entry.has_chat_session);

    /* the show-hat flag alone: bit 0x80 is the hat, not the list order */
    p.size = 0U;
    put_byte(&p, 0x80U);
    put_varint(&p, 1U);
    put(&p, uuid_bytes, 16U);
    put_byte(&p, 1U);
    CHECK(apply(state, 71, &p));
    CHECK(mc_client_state_player_by_id(state, &id, &entry));
    CHECK(entry.show_hat);
    CHECK(entry.list_order == 5);            /* untouched */

    /* the list order alone: bit 0x40, a varint that may be negative */
    p.size = 0U;
    put_byte(&p, 0x40U);
    put_varint(&p, 1U);
    put(&p, uuid_bytes, 16U);
    put_varint(&p, 0xFFFFFFFDU);             /* -3, five varint bytes */
    CHECK(apply(state, 71, &p));
    CHECK(mc_client_state_player_by_id(state, &id, &entry));
    CHECK(entry.list_order == -3);
    CHECK(entry.show_hat);                   /* untouched */

    /* both bits: the priority comes first on the wire, then the hat */
    p.size = 0U;
    put_byte(&p, 0xC0U);
    put_varint(&p, 1U);
    put(&p, uuid_bytes, 16U);
    put_varint(&p, 7U);
    put_byte(&p, 0U);
    CHECK(apply(state, 71, &p));
    CHECK(mc_client_state_player_by_id(state, &id, &entry));
    CHECK(entry.list_order == 7 && !entry.show_hat);

    /* a list order varint that never ends is refused and changes nothing */
    p.size = 0U;
    put_byte(&p, 0x40U);
    put_varint(&p, 1U);
    put(&p, uuid_bytes, 16U);
    put_byte(&p, 0xFFU);
    CHECK(!apply(state, 71, &p));
    CHECK(mc_client_state_player_by_id(state, &id, &entry));
    CHECK(entry.list_order == 7);

    /* more than the vanilla limits: a 20-letter name, a 600-byte session key
     * and a listed value above 1 still apply, like the real client does */
    unsigned char other_uuid[16];
    McUuid other;
    for (int i = 0; i < 16; i++) other_uuid[i] = (unsigned char)(0x60 + i);
    memcpy(&other, other_uuid, sizeof(other));
    p.size = 0U;
    put_byte(&p, 0x03U | 0x08U);
    put_varint(&p, 1U);
    put(&p, other_uuid, 16U);
    put_varint(&p, 20U);
    for (int k = 0; k < 20; k++) put_byte(&p, (unsigned)('a' + k));
    put_varint(&p, 0U);                      /* no properties */
    put_byte(&p, 1U);                        /* chat session present */
    for (int k = 0; k < 16; k++) put_byte(&p, (unsigned)k);   /* session uuid */
    for (int k = 0; k < 8; k++) put_byte(&p, 0U);             /* expires */
    put_varint(&p, 600U);
    for (int k = 0; k < 600; k++) put_byte(&p, (unsigned)((unsigned)k & 0xFFU));
    put_varint(&p, 700U);
    for (int k = 0; k < 700; k++) put_byte(&p, (unsigned)((unsigned)k & 0xFFU));
    put_varint(&p, 2U);                      /* listed above 1 */
    CHECK(apply(state, 71, &p));
    CHECK(mc_client_state_player_by_id(state, &other, &entry));
    CHECK(entry.name != NULL && strcmp(entry.name, "abcdefghijklmnopqrst") == 0);
    CHECK(entry.listed);
    CHECK(entry.has_chat_session);

    /* A live session also applies 71 to the entity projection. Exercise the
     * second decoder and its iterator with the very same proxy profile. */
    McWorld *world = mc_world_create(-64, 384, &error);
    CHECK(world != NULL && mc_world_apply_packet(world, 71, p.data, p.size, &error));
    CHECK(!mc_world_apply_packet(world, 71, p.data, p.size - 1U, &error));
    mc_world_destroy(world);

    mc_client_state_destroy(state);
}

static void test_refusals(void)
{
    McError error = {0};
    McClientState *state = mc_client_state_create(&error);
    Outbox box = {0};
    mc_client_state_set_sender(state, capture, &box);
    /* secure chat enforced by the login packet: sending is refused, the
     * reason is readable, nothing is sent. The flag is set through a login
     * packet in the trace tests; here it is the default (not enforced). */
    CHECK(!mc_client_state_enforces_secure_chat(state));
    CHECK(mc_client_state_send_chat(state, "hi", 1, 2, &error));
    CHECK(box.count == 1U && box.items[0].id == 9);
    /* an overlong message is refused */
    char big[1100];
    memset(big, 'a', sizeof(big) - 1U);
    big[sizeof(big) - 1U] = '\0';
    McError big_error = {0};
    CHECK(!mc_client_state_send_chat(state, big, 1, 2, &big_error));
    CHECK(big_error.code != MC_ERROR_NONE);
    CHECK(box.count == 1U);
    CHECK(!mc_client_state_send_chat(NULL, "x", 1, 2, NULL));
    outbox_clear(&box);
    mc_client_state_destroy(state);
}

static void test_map_pixel_revision(void)
{
    McClientState *state = mc_client_state_create(NULL);
    McError error = {0};
    uint8_t patch[] = {7, 0, 0, 0, 2, 1, 4, 3, 2, 9, 8};
    uint64_t revision = 0, next = 0;
    CHECK(mc_client_state_apply_packet(state, MC_STATE_PLAY, 52, patch, sizeof(patch), &error));
    const unsigned char *pixels = mc_client_state_map_pixels(state, 7, &revision);
    CHECK(pixels && pixels[3*128 + 4] == 9 && pixels[3*128 + 5] == 8);
    CHECK(mc_client_state_apply_packet(state, MC_STATE_PLAY, 52, patch, sizeof(patch), &error));
    CHECK(mc_client_state_map_pixels(state, 7, &next) == pixels && next == revision);
    patch[10] = 11;
    CHECK(mc_client_state_apply_packet(state, MC_STATE_PLAY, 52, patch, sizeof(patch), &error));
    CHECK(mc_client_state_map_pixels(state, 7, &next) == pixels && next != revision && pixels[3*128 + 5] == 11);
    CHECK(mc_client_state_apply_packet(state, MC_STATE_PLAY, 120, NULL, 0, &error));
    CHECK(!mc_client_state_map_pixels(state, 7, NULL));
    mc_client_state_destroy(state);
}

int main(void)
{
    int bad = run_traces();
    test_hud();
    test_boss_lerp();
    test_map_pixel_revision();
    test_hud_mode_switch();
    test_player_info();
    test_refusals();
    if (failures != 0 || bad != 0) {
        fprintf(stderr, "%d failure(s)\n", failures + bad);
        return 1;
    }
    puts("medium state: ok");
    return 0;
}

#endif
