/* physics_live: live check of the MEDIUM 26.3 physics against a vanilla server.
 *
 * A bot built on McSession (protocol 777) joins the local vanilla 26.3 server
 * run by tools/live/local_server.py and plays the scenarios of the MEDIUM
 * physics catalog (docs/superpowers/plans/2026-12-08-medium-physics.md) the
 * way the real client would: one mc_session_tick every 50 ms, packets polled
 * in between. Arenas, items, effects and teleports are set up through the
 * server console (the FIFO and log that local_server.py keeps in its work
 * directory), as the O2 recorder does.
 *
 * Scenarios:
 * - O2 (client layer): read from tests/fixtures/physics/o2/<name>.trace. The
 *   arena is rebuilt at the recorded coordinates from the trace's fill lines,
 *   the start state, the per-tick keys/rotation/use and the console events
 *   come from the trace, and every live tick is compared with the recorded
 *   state of the real 26.3 client.
 * - O1 (Player level): read from tools/physics_oracle/scenarios/o1/<name>.scn.
 *   The arena is translated to its own spot on the flat world (O1 y 63 -> -1),
 *   the Player-level input is turned into keys (zza > 0 forward, xxa > 0
 *   left, ...). O1 traces have no LocalPlayer layer, so there is no state to
 *   compare: these runs check the server's verdict only.
 *
 * Every scenario checks:
 * - no unsolicited clientbound player_position while it runs (teleports the
 *   scenario itself asks for are subtracted);
 * - no "moved wrongly" / "moved too quickly" / kick lines in the server log;
 * - O2 only: the live start state equals the recorded one, and every live
 *   tick equals the recorded tick. Server-side events (a console command, the
 *   server ending a glide, a rocket entity, a block update) reach the client
 *   on a tick set by how the server's and the bot's 50 ms clocks line up, so
 *   a tick may differ only once a server packet has arrived on another tick
 *   than in the recording; the report says from which tick. A difference
 *   with the same server packets on every tick before it is a failure. Such
 *   a run is played again, up to LIVE_TIMING_ATTEMPTS times, with the bot's
 *   tick clock shifted by 10 ms against the server's and each console event
 *   moved so that its first server packet can land on the recorded tick.
 *   A firework rocket's flight time is random on the server, so for
 *   elytra_firework the rocket's LifeTime is set to the recorded one.
 *
 *     physics_live [--host H] [--port P] [--user NAME] [--server-dir DIR]
 *                  [--o2-dir DIR] [--o1-dir DIR] [--only a,b,...] [--list]
 *
 * Defaults: 127.0.0.1, $MC_LOCAL_SERVER_PORT or 25567, PhysBot2 (opped by
 * local_server.py), tools/live/.work/server, the repository fixture and
 * scenario directories (paths relative to the repository root). `make
 * live-physics` starts a fresh server, runs this program and stops it.
 */

#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LIVE_TICK_MS 50
#define LIVE_MAX_TICKS 4096
#define LIVE_MAX_OPTIONS 8
#define LIVE_FILL_LIMIT 32768L
#define LIVE_POST_TICKS 40
#define LIVE_SETTLE_MAX 600
/* O2 runs whose server packets landed on other ticks than in the recording
 * are run again with the bot's tick clock shifted against the server's */
#define LIVE_TIMING_ATTEMPTS 5
#define LIVE_PHASE_STEP_MS 10
/* LifeTime = recorded ticks from add_entity to remove_entities + this */
#define LIVE_ROCKET_LIFETIME_OFFSET 0

/* ---------------------------------------------------------------- utils */

#if defined(__GNUC__) || defined(__clang__)
#define LIVE_PRINTF(format_index, first_arg) \
    __attribute__((format(printf, format_index, first_arg)))
#else
#define LIVE_PRINTF(format_index, first_arg)
#endif

static _Noreturn void die(const char *format, ...) LIVE_PRINTF(1, 2);
typedef struct StrList StrList;
static void strlist_addf(StrList *list, const char *format, ...) LIVE_PRINTF(2, 3);

static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("physics_live: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
    exit(2);
}

static void *xrealloc(void *pointer, size_t size)
{
    void *result = realloc(pointer, size == 0U ? 1U : size);
    if (result == NULL) die("out of memory");
    return result;
}

static char *xstrdup(const char *text)
{
    const size_t length = strlen(text);
    char *copy = xrealloc(NULL, length + 1U);
    memcpy(copy, text, length + 1U);
    return copy;
}

static int64_t now_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + (int64_t)(now.tv_nsec / 1000000L);
}

static void sleep_ms(int64_t ms)
{
    if (ms <= 0) return;
    struct timespec delay;
    delay.tv_sec = (time_t)(ms / 1000);
    delay.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&delay, NULL);
}

struct StrList {
    char **items;
    size_t count, capacity;
};

static void strlist_add(StrList *list, const char *text)
{
    if (list->count == list->capacity) {
        list->capacity = list->capacity == 0U ? 8U : list->capacity * 2U;
        list->items = xrealloc(list->items, list->capacity * sizeof(char *));
    }
    list->items[list->count++] = xstrdup(text);
}

static void strlist_addf(StrList *list, const char *format, ...)
{
    char buffer[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    strlist_add(list, buffer);
}

static void strlist_free(StrList *list)
{
    for (size_t i = 0; i < list->count; i++) free(list->items[i]);
    free(list->items);
    memset(list, 0, sizeof(*list));
}

/* A coordinate for a command: exact round trip, always with a decimal point
 * (vanilla centres a bare integer x/z on the block: "5" means 5.5). */
static void fmt_double(char *out, size_t size, double value)
{
    snprintf(out, size, "%.17g", value);
    if (strpbrk(out, ".eEn") == NULL) strncat(out, ".0", size - strlen(out) - 1U);
}

static void fmt_float(char *out, size_t size, float value)
{
    snprintf(out, size, "%.9g", (double)value);
    if (strpbrk(out, ".eEn") == NULL) strncat(out, ".0", size - strlen(out) - 1U);
}

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static bool parse_hex_double(const char *text, double *out)
{
    char *end = NULL;
    if (strlen(text) != 16U) return false;
    const uint64_t bits = (uint64_t)strtoull(text, &end, 16);
    if (end == NULL || *end != '\0') return false;
    memcpy(out, &bits, sizeof(*out));
    return true;
}

static bool parse_hex_float(const char *text, float *out)
{
    char *end = NULL;
    if (strlen(text) != 8U) return false;
    const uint32_t bits = (uint32_t)strtoul(text, &end, 16);
    if (end == NULL || *end != '\0') return false;
    memcpy(out, &bits, sizeof(*out));
    return true;
}

static size_t split_words(char *line, char **words, size_t max)
{
    size_t count = 0U;
    char *cursor = line;
    while (count < max) {
        while (*cursor == ' ' || *cursor == '\t') cursor++;
        if (*cursor == '\0' || *cursor == '\n' || *cursor == '\r') break;
        words[count++] = cursor;
        while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t'
               && *cursor != '\n' && *cursor != '\r') {
            cursor++;
        }
        if (*cursor == '\0') break;
        *cursor++ = '\0';
    }
    return count;
}

static void chomp(char *line)
{
    size_t length = strlen(line);
    while (length > 0U && (line[length - 1U] == '\n' || line[length - 1U] == '\r'
                           || line[length - 1U] == ' ')) {
        line[--length] = '\0';
    }
}

/* ---------------------------------------------------------------- scenario */

/* A clientbound packet applied before a scenario tick. Server-side events
 * (a console command, the server stopping an elytra glide, the rocket
 * entity of a firework) reach the client on a tick that depends on how the
 * server's and the client's 50 ms clocks happen to line up, so a live run
 * can only follow an O2 trace up to the first tick where these differ. */
typedef struct {
    int32_t tick;
    int32_t id;
} LivePacket;

static int32_t packet_id(const char *name)
{
    const int32_t id = mc_packet_id(MC_MEDIUM_PROTOCOL, MC_STATE_PLAY,
        MC_PACKET_CLIENTBOUND, name);
    if (id < 0) die("no protocol 777 clientbound packet %s", name);
    return id;
}

static int32_t timing_ids[40];
static size_t timing_id_count;

static void timing_ids_init(void)
{
    static const char *const names[] = {
        "spawn_entity", "acknowledge_player_digging", "block_change", "window_items",
        "set_slot", "entity_status", "sync_entity_position", "explosion",
        "game_state_change", "rel_entity_move", "entity_move_look", "entity_look",
        "abilities", "position", "player_rotation", "entity_destroy",
        "remove_entity_effect", "respawn", "multi_block_change", "entity_metadata",
        "entity_velocity", "update_health", "held_item_slot", "set_player_inventory",
        "entity_teleport", "entity_update_attributes", "entity_effect",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        const int32_t id = mc_packet_id(MC_MEDIUM_PROTOCOL, MC_STATE_PLAY,
            MC_PACKET_CLIENTBOUND, names[i]);
        if (id >= 0 && timing_id_count < sizeof(timing_ids) / sizeof(timing_ids[0])) {
            timing_ids[timing_id_count++] = id;
        }
    }
}

static bool timing_id(int32_t id)
{
    for (size_t i = 0; i < timing_id_count; i++) {
        if (timing_ids[i] == id) return true;
    }
    return false;
}

static void packets_add(LivePacket **list, size_t *count, int32_t tick, int32_t id)
{
    *list = xrealloc(*list, (*count + 1U) * sizeof(LivePacket));
    (*list)[*count].tick = tick;
    (*list)[*count].id = id;
    (*count)++;
}

static int compare_ids(const void *a, const void *b)
{
    const int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static size_t packets_at(const LivePacket *list, size_t count, int32_t tick,
    int32_t *ids, size_t max)
{
    size_t n = 0U;
    for (size_t i = 0; i < count && n < max; i++) {
        if (list[i].tick == tick) ids[n++] = list[i].id;
    }
    qsort(ids, n, sizeof(int32_t), compare_ids);
    return n;
}

static void describe_ids(const int32_t *ids, size_t n, char *out, size_t size)
{
    out[0] = '\0';
    if (n == 0U) {
        snprintf(out, size, "none");
        return;
    }
    for (size_t i = 0; i < n; i++) {
        const char *name = mc_packet_name(MC_MEDIUM_PROTOCOL, MC_STATE_PLAY,
            MC_PACKET_CLIENTBOUND, ids[i]);
        const size_t used = strlen(out);
        snprintf(out + used, size - used, "%s%s", i == 0U ? "" : ",",
            name != NULL ? name : "?");
    }
}

/* first tick in from..to whose packets differ between the live run and the
 * trace (scanning backwards from `to` when `last`), 0 when they agree */
static int32_t timing_difference(const LivePacket *live, size_t live_count,
    const LivePacket *recorded, size_t recorded_count, int32_t from, int32_t to,
    bool last, char *out, size_t size)
{
    for (int32_t i = from; i <= to; i++) {
        const int32_t t = last ? to - (i - from) : i;
        int32_t a[64], b[64];
        const size_t na = packets_at(live, live_count, t, a, 64U);
        const size_t nb = packets_at(recorded, recorded_count, t, b, 64U);
        if (na != nb || (na > 0U && memcmp(a, b, na * sizeof(int32_t)) != 0)) {
            char x[256], y[256];
            describe_ids(a, na, x, sizeof(x));
            describe_ids(b, nb, y, sizeof(y));
            snprintf(out, size, "before tick %d live got %s, the trace %s", (int)t, x, y);
            return t;
        }
    }
    return 0;
}

typedef struct {
    int32_t tick;               /* sent to the console right after this tick */
    char *command;
    int32_t shift;              /* ticks later (or earlier) in this attempt */
    int32_t written;            /* the tick it was written after, 0 = not yet */
} LiveEvent;

typedef struct {
    char name[32];
    int32_t value;
} LiveOption;

typedef struct {
    char name[64];
    const char *source;         /* "o1" or "o2" */
    char *skip;                 /* reason when the scenario is not run live */
    StrList build;              /* arena and setup, before the start teleport */
    StrList after_start;        /* once the player stands at the start */
    StrList before_run;         /* once the player has settled there */
    StrList cleanup;
    LiveEvent *events;
    size_t event_count;
    McPlayerInput *inputs;
    size_t tick_count;
    double start[3];
    float start_yaw, start_pitch;
    double stage[3];
    int32_t box[6];             /* x1 y1 z1 x2 y2 z2 of the arena */
    bool has_box;
    bool settle_on_ground;      /* wait until standing still on the ground */
    bool canonical_settle;      /* O2: the recorder's canonical start state */
    bool require_on_ground;
    LiveOption options[LIVE_MAX_OPTIONS];
    size_t option_count;
    int32_t expected_teleports; /* player_position the scenario's events cause */
    bool has_fixture_start;
    McPlayerState fixture_start;
    LivePacket *fixture_packets;      /* the trace's "server" lines (timing ids) */
    size_t fixture_packet_count;
    int32_t rocket_lifetime;          /* LifeTime for the rocket, 0 = leave it */
    McPlayerState *fixture_states;
    bool *fixture_has_state;
} Scenario;

static void scenario_free(Scenario *s)
{
    strlist_free(&s->build);
    strlist_free(&s->after_start);
    strlist_free(&s->before_run);
    strlist_free(&s->cleanup);
    for (size_t i = 0; i < s->event_count; i++) free(s->events[i].command);
    free(s->events);
    free(s->inputs);
    free(s->fixture_states);
    free(s->fixture_has_state);
    free(s->fixture_packets);
    free(s->skip);
    memset(s, 0, sizeof(*s));
}

static void scenario_event(Scenario *s, int32_t tick, const char *command)
{
    s->events = xrealloc(s->events, (s->event_count + 1U) * sizeof(LiveEvent));
    s->events[s->event_count].tick = tick;
    s->events[s->event_count].command = xstrdup(command);
    s->events[s->event_count].shift = 0;
    s->events[s->event_count].written = 0;
    s->event_count++;
    if (strstr(command, " tp ") != NULL || strncmp(command, "tp ", 3) == 0) {
        s->expected_teleports++;
    }
}

static void scenario_option(Scenario *s, const char *name, int32_t value)
{
    for (size_t i = 0; i < s->option_count; i++) {
        if (strcmp(s->options[i].name, name) == 0) {
            s->options[i].value = value;
            return;
        }
    }
    if (s->option_count == LIVE_MAX_OPTIONS) return;
    snprintf(s->options[s->option_count].name, sizeof(s->options[0].name),
        "%s", name);
    s->options[s->option_count].value = value;
    s->option_count++;
}

static void scenario_box_add(Scenario *s, int32_t x1, int32_t y1, int32_t z1,
    int32_t x2, int32_t y2, int32_t z2)
{
    const int32_t lo[3] = {x1 < x2 ? x1 : x2, y1 < y2 ? y1 : y2, z1 < z2 ? z1 : z2};
    const int32_t hi[3] = {x1 < x2 ? x2 : x1, y1 < y2 ? y2 : y1, z1 < z2 ? z2 : z1};
    if (!s->has_box) {
        for (int i = 0; i < 3; i++) {
            s->box[i] = lo[i];
            s->box[i + 3] = hi[i];
        }
        s->has_box = true;
        return;
    }
    for (int i = 0; i < 3; i++) {
        if (lo[i] < s->box[i]) s->box[i] = lo[i];
        if (hi[i] > s->box[i + 3]) s->box[i + 3] = hi[i];
    }
}

static bool scenario_set_ticks(Scenario *s, size_t count)
{
    if (count == 0U || count > LIVE_MAX_TICKS) return false;
    s->inputs = xrealloc(s->inputs, count * sizeof(McPlayerInput));
    memset(s->inputs, 0, count * sizeof(McPlayerInput));
    s->tick_count = count;
    return true;
}

/* Splits a fill of a big box into fills of at most LIVE_FILL_LIMIT blocks
 * (the default max_block_modifications of /fill). */
static void add_fill(StrList *list, int32_t x1, int32_t y1, int32_t z1,
    int32_t x2, int32_t y2, int32_t z2, const char *state)
{
    const long dy = (long)y2 - y1 + 1L, dz = (long)z2 - z1 + 1L;
    long width = LIVE_FILL_LIMIT / (dy * dz);
    if (width < 1L) width = 1L;
    for (long x = x1; x <= x2; x += width) {
        long last = x + width - 1L;
        if (last > x2) last = x2;
        strlist_addf(list, "fill %ld %d %ld %ld %d %d %s", x, (int)y1, (long)z1,
            last, (int)y2, (int)z2, state);
    }
}

/* ---- O2 traces ---- */

typedef struct {
    const char *name;
    const char *items[2];       /* item replace ... (BOT is the bot name) */
    bool require_on_ground;
    /* a firework rocket's flight time is random on the server
     * (FireworkRocketEntity lifetime): set it to the recorded one */
    bool pin_rocket_lifetime;
} O2Setup;

/* The O2 catalog in the recorder's order (tools/physics_recorder/
 * scenarios.py). Items cannot be rebuilt from a trace (the riptide trident's
 * enchantment is only in the setup packet), so they are listed here; the
 * game mode, options, arena and inputs come from the trace. */
static const O2Setup O2_SETUPS[] = {
    {"idle_packets", {NULL, NULL}, true, false},
    {"walk_packets", {NULL, NULL}, true, false},
    {"sprint_key", {NULL, NULL}, true, false},
    {"sprint_double_tap", {NULL, NULL}, true, false},
    {"sneak_toggle", {NULL, NULL}, true, false},
    {"auto_jump", {NULL, NULL}, true, false},
    {"move_towards_closest_space", {NULL, NULL}, true, false},
    {"swim_toggle", {NULL, NULL}, true, false},
    {"creative_double_jump_fly", {NULL, NULL}, true, false},
    {"elytra_start", {"armor.chest with minecraft:elytra", NULL}, true, false},
    {"elytra_firework", {"armor.chest with minecraft:elytra",
                         "hotbar.0 with minecraft:firework_rocket 16"}, true, true},
    {"riptide", {"hotbar.0 with minecraft:trident[enchantments={\"minecraft:riptide\":3}]",
                 NULL}, true, false},
    {"spectator_fly", {NULL, NULL}, false, false},
    {"item_use_slowdown", {"hotbar.0 with minecraft:shield", NULL}, true, false},
    {"server_teleport", {NULL, NULL}, true, false},
    {"wall_stop_sprint", {NULL, NULL}, true, false},
};

static const char *GAME_MODE_NAMES[] = {"survival", "creative", "adventure",
                                        "spectator"};

/* the flat world's own layer at y (bedrock -64, dirt -63..-62, grass -61) */
static bool flat_default(int32_t y1, int32_t y2, const char *state)
{
    if (y1 == -64 && y2 == -64) return strcmp(state, "minecraft:bedrock") == 0;
    if (y1 >= -63 && y2 <= -62) return strcmp(state, "minecraft:dirt") == 0;
    if (y1 == -61 && y2 == -61) {
        return strcmp(state, "minecraft:grass_block[snowy=false]") == 0;
    }
    return false;
}

static bool parse_state_words(char **w, McPlayerState *state, bool with_fall)
{
    double values[7];
    for (int i = 0; i < 6; i++) {
        if (!parse_hex_double(w[i], &values[i])) return false;
    }
    memset(state, 0, sizeof(*state));
    state->x = values[0];
    state->y = values[1];
    state->z = values[2];
    state->motion_x = values[3];
    state->motion_y = values[4];
    state->motion_z = values[5];
    if (!parse_hex_float(w[6], &state->yaw) || !parse_hex_float(w[7], &state->pitch)) {
        return false;
    }
    if (!with_fall) return true;
    if (!parse_hex_double(w[8], &values[6])) return false;
    state->fall_distance = values[6];
    state->pose = (int32_t)strtol(w[9], NULL, 10);
    state->flags = (uint32_t)strtoul(w[10], NULL, 16);
    return true;
}

static bool load_o2(Scenario *s, const O2Setup *setup, const char *directory,
    const char *bot, char *error, size_t error_size)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.trace", directory, setup->name);
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        snprintf(error, error_size, "cannot open %s: %s", path, strerror(errno));
        return false;
    }
    snprintf(s->name, sizeof(s->name), "%s", setup->name);
    s->source = "o2";
    s->canonical_settle = true;
    s->settle_on_ground = setup->require_on_ground;
    s->require_on_ground = setup->require_on_ground;
    int32_t region[6] = {0, 0, 0, 0, 0, 0};
    bool have_region = false, have_start = false;
    StrList blocks = {NULL, 0U, 0U};
    int32_t game_mode = 0;
    size_t ticks = 0U;
    char line[8192];
    /* pass 1: tick count */
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, "tick ", 5) == 0) ticks++;
    }
    if (!scenario_set_ticks(s, ticks)) {
        fclose(file);
        snprintf(error, error_size, "%s: bad tick count %zu", path, ticks);
        return false;
    }
    s->fixture_states = xrealloc(NULL, ticks * sizeof(McPlayerState));
    s->fixture_has_state = xrealloc(NULL, ticks * sizeof(bool));
    memset(s->fixture_has_state, 0, ticks * sizeof(bool));
    rewind(file);
    static const char event_prefix[] = "# console command sent after tick ";
    while (fgets(line, sizeof(line), file) != NULL) {
        chomp(line);
        if (strncmp(line, event_prefix, sizeof(event_prefix) - 1U) == 0) {
            const long tick = strtol(line + sizeof(event_prefix) - 1U, NULL, 10);
            const char *command = strstr(line, "): ");
            if (command == NULL || tick < 1) continue;
            command += 3;
            /* the recorder's bot name -> ours */
            char rewritten[2048];
            size_t out = 0U;
            for (const char *p = command; *p != '\0' && out + 64U < sizeof(rewritten);) {
                if (strncmp(p, "PhysBot1", 8) == 0) {
                    out += (size_t)snprintf(rewritten + out, sizeof(rewritten) - out,
                        "%s", bot);
                    p += 8;
                } else {
                    rewritten[out++] = *p++;
                }
            }
            rewritten[out] = '\0';
            scenario_event(s, (int32_t)tick, rewritten);
            continue;
        }
        char *comment = NULL;
        if (line[0] != '#') {
            comment = strstr(line, "  # ");
            if (comment != NULL) {
                *comment = '\0';
                comment += 4;
            }
        }
        char *w[16];
        const size_t n = split_words(line, w, 16U);
        if (n == 0U) continue;
        if (n >= 8U && strcmp(w[0], "#@") == 0 && strcmp(w[1], "region") == 0) {
            for (int i = 0; i < 6; i++) region[i] = (int32_t)strtol(w[2 + i], NULL, 10);
            have_region = true;
        } else if (n >= 13U && strcmp(w[0], "#@") == 0
                   && strcmp(w[1], "start-state") == 0) {
            s->has_fixture_start = parse_state_words(w + 2, &s->fixture_start, true);
        } else if (n >= 4U && strcmp(w[0], "#@") == 0 && strcmp(w[1], "use") == 0) {
            const long tick = strtol(w[2], NULL, 10);
            if (tick >= 1 && (size_t)tick <= s->tick_count) {
                s->inputs[tick - 1].use = strcmp(w[3], "1") == 0;
            }
        } else if (n == 8U && strcmp(w[0], "fill") == 0 && comment != NULL) {
            const int32_t y1 = (int32_t)strtol(w[2], NULL, 10);
            const int32_t y2 = (int32_t)strtol(w[5], NULL, 10);
            if (!flat_default(y1, y2, comment)) {
                strlist_addf(&blocks, "fill %s %s %s %s %s %s %s", w[1], w[2], w[3],
                    w[4], w[5], w[6], comment);
                scenario_box_add(s, (int32_t)strtol(w[1], NULL, 10), y1,
                    (int32_t)strtol(w[3], NULL, 10), (int32_t)strtol(w[4], NULL, 10),
                    y2, (int32_t)strtol(w[6], NULL, 10));
            }
        } else if (n == 5U && strcmp(w[0], "block") == 0 && comment != NULL) {
            strlist_addf(&blocks, "setblock %s %s %s %s", w[1], w[2], w[3], comment);
            const int32_t x = (int32_t)strtol(w[1], NULL, 10);
            const int32_t y = (int32_t)strtol(w[2], NULL, 10);
            const int32_t z = (int32_t)strtol(w[3], NULL, 10);
            scenario_box_add(s, x, y, z, x, y, z);
        } else if (n == 2U && strcmp(w[0], "gamemode") == 0) {
            game_mode = (int32_t)strtol(w[1], NULL, 10);
        } else if (n == 3U && strcmp(w[0], "option") == 0) {
            int32_t value = 0;
            if (strcmp(w[2], "true") == 0) value = 1;
            else if (strcmp(w[2], "false") == 0) value = 0;
            else value = (int32_t)strtol(w[2], NULL, 10);
            scenario_option(s, w[1], value);
        } else if (n == 3U && strcmp(w[0], "attribute") == 0) {
            double base = 0.0;
            if (parse_hex_double(w[2], &base)) {
                char text[64];
                fmt_double(text, sizeof(text), base);
                strlist_addf(&s->build, "attribute %s %s base set %s", bot, w[1], text);
                strlist_addf(&s->cleanup, "attribute %s %s base reset", bot, w[1]);
            }
        } else if (n == 4U && strcmp(w[0], "effect") == 0) {
            const long amplifier = strtol(w[2], NULL, 10);
            const long duration = strtol(w[3], NULL, 10);
            strlist_addf(&s->build, "effect give %s %s %ld %ld true", bot, w[1],
                (duration + 19L) / 20L, amplifier);
        } else if (n == 4U && strcmp(w[0], "border") == 0) {
            double cx = 0.0, cz = 0.0, size = 0.0;
            if (parse_hex_double(w[1], &cx) && parse_hex_double(w[2], &cz)
                && parse_hex_double(w[3], &size)
                && (cx != 0.0 || cz != 0.0 || size != 59999968.0)) {
                char a[64], b[64], c[64];
                fmt_double(a, sizeof(a), cx);
                fmt_double(b, sizeof(b), cz);
                fmt_double(c, sizeof(c), size);
                strlist_addf(&s->after_start, "worldborder center %s %s", a, b);
                strlist_addf(&s->after_start, "worldborder set %s", c);
            }
        } else if (n == 10U && strcmp(w[0], "start") == 0) {
            McPlayerState start;
            if (parse_state_words(w + 1, &start, false)) {
                s->start[0] = start.x;
                s->start[1] = start.y;
                s->start[2] = start.z;
                s->start_yaw = start.yaw;
                s->start_pitch = start.pitch;
                have_start = true;
            }
        } else if (n == 6U && strcmp(w[0], "tick") == 0 && strcmp(w[2], "keys") == 0) {
            const long tick = strtol(w[1], NULL, 10);
            if (tick >= 1 && (size_t)tick <= s->tick_count && strlen(w[3]) == 7U) {
                McPlayerInput *input = &s->inputs[tick - 1];
                const char *k = w[3];
                input->forward = k[0] == '1';
                input->backward = k[1] == '1';
                input->left = k[2] == '1';
                input->right = k[3] == '1';
                input->jump = k[4] == '1';
                input->shift = k[5] == '1';
                input->sprint = k[6] == '1';
                if (!parse_hex_float(w[4], &input->yaw)
                    || !parse_hex_float(w[5], &input->pitch)) {
                    fclose(file);
                    snprintf(error, error_size, "%s: bad tick %ld", path, tick);
                    strlist_free(&blocks);
                    return false;
                }
            }
        } else if (n == 4U && strcmp(w[0], "server") == 0) {
            const long tick = strtol(w[1], NULL, 10);
            const int32_t id = (int32_t)strtol(w[2], NULL, 10);
            if (tick >= 1 && timing_id(id)) {
                packets_add(&s->fixture_packets, &s->fixture_packet_count,
                    (int32_t)tick, id);
            }
        } else if (n == 13U && strcmp(w[0], "state") == 0) {
            const long tick = strtol(w[1], NULL, 10);
            if (tick >= 1 && (size_t)tick <= s->tick_count
                && parse_state_words(w + 2, &s->fixture_states[tick - 1], true)) {
                s->fixture_has_state[tick - 1] = true;
            }
        }
    }
    fclose(file);
    if (!have_region || !have_start) {
        strlist_free(&blocks);
        snprintf(error, error_size, "%s: no region or start line", path);
        return false;
    }
    /* clear the arena (and the start column, where an event may have put
     * a block on an earlier run), restore the flat layers it covers, then
     * the recorded non-flat blocks */
    const int32_t sx = (int32_t)floor(s->start[0]);
    const int32_t sy = (int32_t)floor(s->start[1]);
    const int32_t sz = (int32_t)floor(s->start[2]);
    scenario_box_add(s, sx, sy, sz, sx, sy + 2, sz);
    int32_t c[6];
    for (int i = 0; i < 6; i++) c[i] = s->box[i] + (i < 3 ? -2 : 2);
    if (c[1] < -63) c[1] = -63;
    StrList arena = {NULL, 0U, 0U};
    add_fill(&arena, c[0], c[1] > -60 ? c[1] : -60, c[2], c[3], c[4] > -60 ? c[4] : -60,
        c[5], "minecraft:air");
    if (c[1] < -60) {
        if (c[1] <= -62) {
            add_fill(&arena, c[0], c[1], c[2], c[3], -62, c[5], "minecraft:dirt");
        }
        add_fill(&arena, c[0], -61, c[2], c[3], -61, c[5],
            "minecraft:grass_block[snowy=false]");
    }
    for (size_t i = 0; i < blocks.count; i++) strlist_add(&arena, blocks.items[i]);
    strlist_free(&blocks);
    /* setup order of the recorder: arena, then items and game mode */
    for (size_t i = 0; i < s->build.count; i++) strlist_add(&arena, s->build.items[i]);
    strlist_free(&s->build);
    s->build = arena;
    if (game_mode >= 0 && game_mode <= 3 && game_mode != 0) {
        strlist_addf(&s->build, "gamemode %s %s", GAME_MODE_NAMES[game_mode], bot);
    }
    for (int i = 0; i < 2; i++) {
        if (setup->items[i] != NULL) {
            strlist_addf(&s->build, "item replace entity %s %s", bot, setup->items[i]);
        }
    }
    if (setup->pin_rocket_lifetime) {
        /* ticks between the rocket's add_entity and its remove_entities in
         * the recording: the server sends both at the end of a server tick,
         * and the rocket explodes on the tick its life passes LifeTime */
        const int32_t add = packet_id("spawn_entity");
        const int32_t remove = packet_id("entity_destroy");
        int32_t added = 0;
        for (size_t i = 0; i < s->fixture_packet_count; i++) {
            const LivePacket *packet = &s->fixture_packets[i];
            if (added == 0 && packet->id == add) {
                added = packet->tick;
            } else if (added > 0 && packet->id == remove) {
                s->rocket_lifetime = packet->tick - added + LIVE_ROCKET_LIFETIME_OFFSET;
                break;
            }
        }
    }
    /* stand next to the region (outside it) so its chunks load first */
    s->stage[0] = floor(s->start[0]) + 0.5;
    s->stage[1] = -60.0;
    s->stage[2] = (double)region[2] - 6.5;
    return true;
}

/* ---- O1 scenario files ---- */

typedef struct {
    const char *name;
    const char *skip;           /* not run live, with the reason */
    bool absolute;              /* coordinates are already absolute */
    bool glide_start;           /* start gliding in the air with a jump press */
    bool wind_charge;           /* knockback from a wind charge at tick 1 */
} O1Live;

static const O1Live O1_LIVE[] = {
    {"void_fall", "a vanilla server kills a player 64 blocks below min_y and "
                  "respawns it; covered by the O1 trace only", false, false, false},
    {"far_coordinates", NULL, true, false, false},
    {"elytra_glide", NULL, false, true, false},
    {"elytra_dive", NULL, false, true, false},
    {"knockback_velocity", NULL, false, false, true},
};

static const O1Live *o1_live(const char *name)
{
    for (size_t i = 0; i < sizeof(O1_LIVE) / sizeof(O1_LIVE[0]); i++) {
        if (strcmp(O1_LIVE[i].name, name) == 0) return &O1_LIVE[i];
    }
    return NULL;
}

#define O1_Y_OFFSET (-64)        /* O1 floor y 63 -> live y -1 */

static bool load_o1(Scenario *s, const char *directory, const char *name,
    int index, const char *bot, char *error, size_t error_size)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.scn", directory, name);
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        snprintf(error, error_size, "cannot open %s: %s", path, strerror(errno));
        return false;
    }
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->source = "o1";
    const O1Live *live = o1_live(name);
    if (live != NULL && live->skip != NULL) s->skip = xstrdup(live->skip);
    const bool absolute = live != NULL && live->absolute;
    const bool glide = live != NULL && live->glide_start;
    /* each O1 arena on its own spot: row z = 1032, 256 blocks apart */
    const int32_t ox = absolute ? 0 : 256 * (index + 1) + 8;
    const int32_t oz = absolute ? 0 : 1032;
    const size_t prefix = glide ? 2U : 0U;
    StrList blocks = {NULL, 0U, 0U};
    bool on_ground = false, have_start = false;
    size_t ticks = 0U;
    char line[4096];
    while (fgets(line, sizeof(line), file) != NULL) {
        char *hash = strchr(line, '#');
        if (hash != NULL) *hash = '\0';
        char *w[16];
        const size_t n = split_words(line, w, 16U);
        if (n == 2U && strcmp(w[0], "ticks") == 0) {
            ticks = (size_t)strtoul(w[1], NULL, 10);
            if (!scenario_set_ticks(s, ticks + prefix)) {
                fclose(file);
                strlist_free(&blocks);
                snprintf(error, error_size, "%s: bad ticks", path);
                return false;
            }
        } else if ((n == 8U && strcmp(w[0], "fill") == 0)
                   || (n == 5U && strcmp(w[0], "block") == 0)) {
            const bool fill = w[0][0] == 'f';
            long v[6];
            for (int i = 0; i < (fill ? 6 : 3); i++) v[i] = strtol(w[1 + i], NULL, 10);
            if (!fill) {
                v[3] = v[0];
                v[4] = v[1];
                v[5] = v[2];
            }
            const int32_t x1 = (int32_t)(v[0] + ox), y1 = (int32_t)(v[1] + O1_Y_OFFSET);
            const int32_t z1 = (int32_t)(v[2] + oz), x2 = (int32_t)(v[3] + ox);
            const int32_t y2 = (int32_t)(v[4] + O1_Y_OFFSET), z2 = (int32_t)(v[5] + oz);
            if (fill) {
                strlist_addf(&blocks, "fill %d %d %d %d %d %d %s", (int)x1, (int)y1,
                    (int)z1, (int)x2, (int)y2, (int)z2, w[7]);
            } else {
                strlist_addf(&blocks, "setblock %d %d %d %s", (int)x1, (int)y1,
                    (int)z1, w[4]);
            }
            scenario_box_add(s, x1, y1, z1, x2, y2, z2);
        } else if (n == 4U && strcmp(w[0], "border") == 0) {
            char a[64], b[64];
            fmt_double(a, sizeof(a), strtod(w[1], NULL) + ox);
            fmt_double(b, sizeof(b), strtod(w[2], NULL) + oz);
            strlist_addf(&s->after_start, "worldborder center %s %s", a, b);
            strlist_addf(&s->after_start, "worldborder set %s", w[3]);
            strlist_add(&s->cleanup, "worldborder center 0.0 0.0");
            strlist_add(&s->cleanup, "worldborder set 59999968");
        } else if (n == 2U && strcmp(w[0], "gamemode") == 0) {
            strlist_addf(&s->build, "gamemode %s %s", w[1], bot);
        } else if (n == 3U && strcmp(w[0], "attribute") == 0) {
            strlist_addf(&s->build, "attribute %s %s base set %s", bot, w[1], w[2]);
            strlist_addf(&s->cleanup, "attribute %s %s base reset", bot, w[1]);
        } else if (n == 4U && strcmp(w[0], "effect") == 0) {
            /* the O1 start state already has the effect: given once the
             * player has settled, so levitation does not lift it first */
            const long amplifier = strtol(w[2], NULL, 10);
            const long duration = strtol(w[3], NULL, 10);
            strlist_addf(&s->before_run, "effect give %s %s %ld %ld true", bot, w[1],
                (duration + 19L) / 20L, amplifier);
        } else if (n == 3U && strcmp(w[0], "equip") == 0) {
            const char *slot = strcmp(w[1], "head") == 0 ? "armor.head"
                : strcmp(w[1], "chest") == 0 ? "armor.chest"
                : strcmp(w[1], "legs") == 0 ? "armor.legs" : "armor.feet";
            strlist_addf(&s->build, "item replace entity %s %s with %s", bot, slot, w[2]);
        } else if (n == 6U && strcmp(w[0], "entity") == 0) {
            char x[64], y[64], z[64], yaw[64];
            fmt_double(x, sizeof(x), strtod(w[2], NULL) + ox);
            fmt_double(y, sizeof(y), strtod(w[3], NULL) + O1_Y_OFFSET);
            fmt_double(z, sizeof(z), strtod(w[4], NULL) + oz);
            fmt_float(yaw, sizeof(yaw), strtof(w[5], NULL));
            strlist_addf(&blocks, "summon %s %s %s %s {Rotation:[%sf,0.0f]}", w[1], x, y,
                z, yaw);
        } else if (n == 10U && strcmp(w[0], "start") == 0) {
            s->start[0] = strtod(w[1], NULL) + ox;
            s->start[1] = strtod(w[2], NULL) + O1_Y_OFFSET;
            s->start[2] = strtod(w[3], NULL) + oz;
            s->start_yaw = strtof(w[7], NULL);
            s->start_pitch = strtof(w[8], NULL);
            on_ground = strcmp(w[9], "1") == 0;
            have_start = true;
        } else if (n == 10U && strcmp(w[0], "input") == 0) {
            const long first = strtol(w[1], NULL, 10), last = strtol(w[2], NULL, 10);
            const float xxa = strtof(w[3], NULL), zza = strtof(w[4], NULL);
            for (long t = first; t <= last; t++) {
                if (t < 1 || (size_t)t > ticks) continue;
                McPlayerInput *input = &s->inputs[(size_t)t - 1U + prefix];
                input->forward = zza > 0.0F;
                input->backward = zza < 0.0F;
                input->left = xxa > 0.0F;
                input->right = xxa < 0.0F;
                input->jump = strcmp(w[5], "1") == 0;
                input->sprint = strcmp(w[6], "1") == 0;
                input->shift = strcmp(w[7], "1") == 0;
                input->yaw = strtof(w[8], NULL);
                input->pitch = strtof(w[9], NULL);
            }
        }
    }
    fclose(file);
    if (!have_start || s->tick_count == 0U) {
        strlist_free(&blocks);
        snprintf(error, error_size, "%s: no start or ticks", path);
        return false;
    }
    if (glide) {
        /* O1 starts these already gliding; live, the player falls from the
         * start for one tick and presses jump in the air (START_FALL_FLYING) */
        for (size_t i = 0; i < prefix; i++) {
            s->inputs[i] = s->inputs[prefix];
            s->inputs[i].forward = s->inputs[i].backward = false;
            s->inputs[i].left = s->inputs[i].right = false;
            s->inputs[i].sprint = s->inputs[i].shift = false;
            s->inputs[i].jump = i == 1U;
            s->inputs[i].yaw = s->start_yaw;
            s->inputs[i].pitch = s->start_pitch;
        }
    }
    if (live != NULL && live->wind_charge) {
        /* O1 starts with a set velocity; live, a wind charge bursts on the
         * floor in front of the player: explode knockback (and the server's
         * own velocity packets) instead */
        char x[64], y[64], z[64];
        fmt_double(x, sizeof(x), s->start[0]);
        fmt_double(y, sizeof(y), s->start[1] + 2.5);
        fmt_double(z, sizeof(z), s->start[2] + 1.0);
        char command[256];
        snprintf(command, sizeof(command),
            "summon minecraft:wind_charge %s %s %s {Motion:[0.0d,-1.0d,0.0d]}", x, y, z);
        scenario_event(s, 1, command);
    }
    const int32_t sx = (int32_t)floor(s->start[0]);
    const int32_t sy = (int32_t)floor(s->start[1]);
    const int32_t sz = (int32_t)floor(s->start[2]);
    scenario_box_add(s, sx, sy, sz, sx, sy + 2, sz);
    int32_t c[6];
    for (int i = 0; i < 6; i++) c[i] = s->box[i] + (i < 3 ? -2 : 2);
    if (c[1] < -60) c[1] = -60;
    if (c[4] > 300) c[4] = 300;
    StrList arena = {NULL, 0U, 0U};
    add_fill(&arena, c[0], c[1], c[2], c[3], c[4], c[5], "minecraft:air");
    for (size_t i = 0; i < blocks.count; i++) strlist_add(&arena, blocks.items[i]);
    strlist_free(&blocks);
    for (size_t i = 0; i < s->build.count; i++) strlist_add(&arena, s->build.items[i]);
    strlist_free(&s->build);
    s->build = arena;
    s->settle_on_ground = on_ground;
    s->require_on_ground = on_ground;
    s->stage[0] = floor(s->start[0]) + 0.5;
    s->stage[1] = -60.0;
    s->stage[2] = (double)c[2] - 8.5;
    /* an arena against the -z edge of the world: stand on its +z side */
    if (s->stage[2] < -29999983.5) s->stage[2] = (double)c[5] + 8.5;
    scenario_option(s, "autoJump", 0);
    scenario_option(s, "toggleCrouch", 0);
    scenario_option(s, "toggleSprint", 0);
    scenario_option(s, "sprintWindow", 7);
    return true;
}

/* ---------------------------------------------------------------- bot */

typedef struct {
    McSession *session;
    const char *host;
    uint16_t port;
    const char *user;
    char fifo[1024];
    char log_path[1024];
    long log_pos;               /* bytes of the server log already read */
    char *log;                  /* log text read since the scenario began */
    size_t log_length, log_capacity;
    int64_t next_tick;
    uint64_t ticks;
    int32_t entity_id;
    bool spawned;
    unsigned positions;         /* clientbound player_position received */
    unsigned velocity_packets;  /* set_entity_motion for the bot */
    unsigned explosions;
    uint64_t last_player_packet; /* tick of the last packet touching the player */
    bool in_run;                /* the scripted ticks and the idle after them */
    int32_t run_tick;           /* scripted ticks done */
    LivePacket *run_packets;    /* timing packets received during the run */
    size_t run_packet_count;
    bool disconnected;
    char disconnect_reason[256];
    int marker;
    int32_t id_login, id_position, id_disconnect, id_velocity, id_explosion;
    int32_t id_metadata, id_attributes, id_effect, id_remove_effect, id_spawn;
    bool entity_spawned;        /* a spawn_entity arrived during the run */
    int32_t quiet_ids[24];
    size_t quiet_count;
} Bot;

static bool read_varint(const unsigned char *data, size_t size, size_t *offset,
    int32_t *out)
{
    uint32_t value = 0U;
    for (int shift = 0; shift < 35; shift += 7) {
        if (*offset >= size) return false;
        const unsigned char byte = data[(*offset)++];
        value |= (uint32_t)(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0U) {
            *out = (int32_t)value;
            return true;
        }
    }
    return false;
}

static double read_be_double(const unsigned char *data)
{
    uint64_t bits = 0U;
    for (int i = 0; i < 8; i++) bits = bits << 8 | data[i];
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void bot_on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size)
{
    Bot *bot = userdata;
    if (state != MC_STATE_PLAY) return;
    if (id == bot->id_login && size >= 4U) {
        bot->entity_id = (int32_t)((uint32_t)payload[0] << 24 | (uint32_t)payload[1] << 16
                                   | (uint32_t)payload[2] << 8 | (uint32_t)payload[3]);
        bot->spawned = true;
    }
    if (id == bot->id_disconnect) {
        bot->disconnected = true;
        const size_t length = size < sizeof(bot->disconnect_reason) - 1U
            ? size : sizeof(bot->disconnect_reason) - 1U;
        for (size_t i = 0; i < length; i++) {
            const unsigned char c = payload[i];
            bot->disconnect_reason[i] = c >= 32U && c < 127U ? (char)c : '.';
        }
        bot->disconnect_reason[length] = '\0';
    }
    if (id == bot->id_position) {
        bot->positions++;
        size_t offset = 0U;
        int32_t teleport = 0;
        if (bot->in_run && read_varint(payload, size, &offset, &teleport)
            && size >= offset + 24U + 24U + 8U + 4U) {
            const unsigned char *flags = payload + size - 4U;
            printf("      player_position before tick %d: id %d pos %.6f %.6f %.6f "
                   "relative flags 0x%02x%02x%02x%02x\n",
                (int)bot->run_tick + 1, (int)teleport,
                read_be_double(payload + offset), read_be_double(payload + offset + 8U),
                read_be_double(payload + offset + 16U), flags[0], flags[1], flags[2],
                flags[3]);
        }
    }
    if (bot->in_run && timing_id(id)) {
        packets_add(&bot->run_packets, &bot->run_packet_count, bot->run_tick + 1, id);
    }
    if (bot->in_run && id == bot->id_spawn) bot->entity_spawned = true;
    bool self = true;
    if (id == bot->id_velocity || id == bot->id_metadata || id == bot->id_attributes
        || id == bot->id_effect || id == bot->id_remove_effect) {
        size_t offset = 0U;
        int32_t entity = 0;
        self = read_varint(payload, size, &offset, &entity) && entity == bot->entity_id;
        if (self && id == bot->id_velocity) bot->velocity_packets++;
    }
    if (id == bot->id_explosion) bot->explosions++;
    if (!self) return;
    for (size_t i = 0; i < bot->quiet_count; i++) {
        if (bot->quiet_ids[i] == id) {
            bot->last_player_packet = bot->ticks;
            break;
        }
    }
}

static void bot_init_ids(Bot *bot)
{
    bot->id_login = packet_id("login");
    bot->id_position = packet_id("position");
    bot->id_disconnect = packet_id("kick_disconnect");
    bot->id_velocity = packet_id("entity_velocity");
    bot->id_explosion = packet_id("explosion");
    bot->id_metadata = packet_id("entity_metadata");
    bot->id_attributes = packet_id("entity_update_attributes");
    bot->id_effect = packet_id("entity_effect");
    bot->id_remove_effect = packet_id("remove_entity_effect");
    bot->id_spawn = packet_id("spawn_entity");
    /* the recorder's "server packets still arriving" set, for the player */
    static const char *const quiet[] = {
        "position", "entity_velocity", "entity_metadata", "entity_update_attributes",
        "entity_effect", "remove_entity_effect", "abilities", "game_state_change",
        "block_change", "multi_block_change", "map_chunk", "unload_chunk",
        "explosion", "window_items", "set_slot", "update_health", "held_item_slot",
        "spawn_entity", "entity_destroy", "login", "respawn",
    };
    for (size_t i = 0; i < sizeof(quiet) / sizeof(quiet[0]); i++) {
        const int32_t id = mc_packet_id(MC_MEDIUM_PROTOCOL, MC_STATE_PLAY,
            MC_PACKET_CLIENTBOUND, quiet[i]);
        if (id >= 0 && bot->quiet_count < sizeof(bot->quiet_ids) / sizeof(bot->quiet_ids[0])) {
            bot->quiet_ids[bot->quiet_count++] = id;
        }
    }
}

/* ---- server console and log ---- */

static void log_sync(Bot *bot)
{
    FILE *file = fopen(bot->log_path, "rb");
    if (file == NULL) return;
    if (fseek(file, bot->log_pos, SEEK_SET) != 0) {
        fclose(file);
        return;
    }
    char buffer[65536];
    size_t got;
    while ((got = fread(buffer, 1U, sizeof(buffer), file)) > 0U) {
        if (bot->log_length + got + 1U > bot->log_capacity) {
            bot->log_capacity = (bot->log_length + got + 1U) * 2U;
            bot->log = xrealloc(bot->log, bot->log_capacity);
        }
        memcpy(bot->log + bot->log_length, buffer, got);
        bot->log_length += got;
        bot->log[bot->log_length] = '\0';
        bot->log_pos += (long)got;
    }
    fclose(file);
}

static void log_reset(Bot *bot)
{
    log_sync(bot);
    bot->log_length = 0U;
    if (bot->log != NULL) bot->log[0] = '\0';
}

static bool console_write(Bot *bot, const char *command)
{
    const int fd = open(bot->fifo, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return false;
    char line[2048];
    const int length = snprintf(line, sizeof(line), "%s\n", command);
    bool ok = length > 0 && (size_t)length < sizeof(line);
    size_t written = 0U;
    while (ok && written < (size_t)length) {
        const ssize_t n = write(fd, line + written, (size_t)length - written);
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) {
                sleep_ms(1);
                continue;
            }
            ok = false;
        } else {
            written += (size_t)n;
        }
    }
    close(fd);
    return ok;
}

/* ---- ticking ---- */

static void bot_state(const Bot *bot, McPlayerState *state)
{
    mc_local_player_state(mc_session_player(bot->session), state);
}

/* polls packets until the next 50 ms tick boundary (Minecraft.runTick
 * handles packets, then ticks) */
static bool bot_wait(Bot *bot)
{
    char error[512] = {0};
    for (;;) {
        const int64_t now = now_ms();
        if (now >= bot->next_tick) {
            if (now - bot->next_tick > 250) bot->next_tick = now; /* fell behind */
            break;
        }
        const int polled = mc_session_poll(bot->session,
            (uint32_t)(bot->next_tick - now), error, sizeof(error));
        if (polled < 0) {
            if (!bot->disconnected) {
                bot->disconnected = true;
                snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason),
                    "poll: %s", error);
            }
            return false;
        }
    }
    bot->next_tick += LIVE_TICK_MS;
    return !bot->disconnected;
}

/* runs one client tick */
static bool bot_step(Bot *bot, const McPlayerInput *input)
{
    char error[512] = {0};
    if (mc_session_tick(bot->session, input, error, sizeof(error)) != 0) {
        bot->disconnected = true;
        snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason), "tick: %s",
            error);
        return false;
    }
    bot->ticks++;
    if (bot->in_run) bot->run_tick++;
    log_sync(bot);
    return !bot->disconnected;
}

static bool bot_tick(Bot *bot, const McPlayerInput *input)
{
    return bot_wait(bot) && bot_step(bot, input);
}

/* a tick without keys that keeps the camera where the player looks now,
 * read after the packets (a teleport's rotation stays); `seen` gets the
 * state between the packets and the tick */
static bool bot_idle_seen(Bot *bot, McPlayerState *seen)
{
    if (!bot_wait(bot)) return false;
    bot_state(bot, seen);
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    input.yaw = seen->yaw;
    input.pitch = seen->pitch;
    return bot_step(bot, &input);
}

static bool bot_idle(Bot *bot)
{
    McPlayerState seen;
    return bot_idle_seen(bot, &seen);
}

static bool bot_idle_ticks(Bot *bot, int count)
{
    for (int i = 0; i < count; i++) {
        if (!bot_idle(bot)) return false;
    }
    return true;
}

/* Console replies that mean a command did not do what was asked (as in
 * local_server.py). */
static const char *const COMMAND_ERRORS[] = {
    "Unknown or incomplete command", "Incorrect argument", "<--[HERE]",
    "No player was found", "No entity was found", "That position is not loaded",
    "Could not set the block", "Expected ", "Invalid ", "Unknown ", "Can't ",
    "cannot ", "is not ", "Too many blocks", "out of the world",
};

/* Runs one console command while the bot keeps ticking; a `say` marker
 * after it shows when the server executed it. Returns false (with the
 * feedback in error) on a command error or timeout. */
static bool bot_command(Bot *bot, const char *command, char *error, size_t error_size)
{
    for (int attempt = 0; attempt < 40; attempt++) {
        char marker[96];
        snprintf(marker, sizeof(marker), "physics-live-mark-%ld-%d", (long)getpid(),
            ++bot->marker);
        log_sync(bot);
        const size_t offset = bot->log_length;
        char say[160];
        snprintf(say, sizeof(say), "say %s", marker);
        if (!console_write(bot, command) || !console_write(bot, say)) {
            snprintf(error, error_size, "cannot write the server console %s", bot->fifo);
            return false;
        }
        const int64_t deadline = now_ms() + 30000;
        const char *found = NULL;
        while ((found = bot->log == NULL ? NULL : strstr(bot->log + offset, marker)) == NULL) {
            if (now_ms() > deadline) {
                snprintf(error, error_size, "%s: no reply from the server", command);
                return false;
            }
            if (!bot_idle(bot)) {
                snprintf(error, error_size, "%s: disconnected (%s)", command,
                    bot->disconnect_reason);
                return false;
            }
        }
        /* feedback lines between the command and the marker's line */
        const size_t start = offset;
        size_t end = (size_t)(found - bot->log);
        while (end > start && bot->log[end - 1U] != '\n') end--;
        bool retry = false, failed = false;
        error[0] = '\0';
        const char *line = bot->log + start;
        while (line < bot->log + end) {
            const char *eol = memchr(line, '\n', (size_t)(bot->log + end - line));
            if (eol == NULL) eol = bot->log + end;
            const size_t length = (size_t)(eol - line);
            char text[1024];
            snprintf(text, sizeof(text), "%.*s", (int)(length < 1000U ? length : 1000U), line);
            if (strstr(text, "System chat: ") != NULL) {
                for (size_t i = 0; i < sizeof(COMMAND_ERRORS) / sizeof(COMMAND_ERRORS[0]); i++) {
                    if (strstr(text, COMMAND_ERRORS[i]) != NULL) {
                        if (strstr(text, "That position is not loaded") != NULL) retry = true;
                        else failed = true;
                        snprintf(error, error_size, "%s: %s", command,
                            strstr(text, "System chat: ") + 13);
                        break;
                    }
                }
            }
            line = eol + 1;
        }
        if (failed) return false;
        if (!retry) return true;
        if (!bot_idle_ticks(bot, 5)) return false;
    }
    return false;
}

static bool bot_connect(Bot *bot, char *error, size_t error_size)
{
    if (bot->session != NULL) mc_session_destroy(bot->session);
    bot->session = mc_session_create(error, error_size);
    if (bot->session == NULL) return false;
    McCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = bot_on_packet;
    mc_session_set_callbacks(bot->session, &callbacks, bot);
    bot->spawned = false;
    bot->disconnected = false;
    bot->disconnect_reason[0] = '\0';
    bot->positions = 0U;
    if (mc_session_connect(bot->session, bot->host, bot->port, bot->user, error,
            error_size) != 0) {
        return false;
    }
    /* the O2 recorder's client ran with renderDistance 10; LOW's CONFIGURATION
     * default asks for 2 chunks */
    McClientInformation information;
    memset(&information, 0, sizeof(information));
    information.locale = "en_us";
    information.view_distance = 10;
    information.chat_colors = true;
    information.skin_parts = 0x7FU;
    information.show_cape = true;
    information.main_hand = 1;
    information.server_listing = true;
    if (mc_client_send_client_information(mc_session_client(bot->session),
            &information, error, error_size) != 0) {
        return false;
    }
    bot->next_tick = now_ms();
    const int64_t deadline = now_ms() + 60000;
    for (;;) {
        if (bot->spawned && bot->positions > 0U) {
            McPlayerState state;
            bot_state(bot, &state);
            if (mc_world_get_block(mc_session_world(bot->session), (int32_t)floor(state.x),
                    (int32_t)floor(state.y), (int32_t)floor(state.z)) >= 0) {
                break;
            }
        }
        if (now_ms() > deadline) {
            snprintf(error, error_size, "no spawn within 60 s");
            return false;
        }
        if (!bot_idle(bot)) {
            snprintf(error, error_size, "disconnected while joining: %s",
                bot->disconnect_reason);
            return false;
        }
    }
    return bot_idle_ticks(bot, 20);
}

/* ---------------------------------------------------------------- run */

typedef struct {
    const char *status;         /* PASS FAIL SKIP ERROR */
    size_t ticks;
    int unsolicited;
    unsigned teleports;
    int log_warnings;
    char start[48];
    char fixture[160];
    char final[48];
    char note[512];
    bool timing;                /* the trace parted only after a server-timing difference */
} Result;

static const char *STATE_FIELDS[] = {"x", "y", "z", "motion_x", "motion_y",
    "motion_z", "yaw", "pitch", "fall_distance", "pose", "flags"};

/* index of the first field where a and b differ (bit-exact), -1 if equal */
static int state_diff(const McPlayerState *a, const McPlayerState *b)
{
    const double ad[7] = {a->x, a->y, a->z, a->motion_x, a->motion_y, a->motion_z,
                          a->fall_distance};
    const double bd[7] = {b->x, b->y, b->z, b->motion_x, b->motion_y, b->motion_z,
                          b->fall_distance};
    for (int i = 0; i < 6; i++) {
        if (double_bits(ad[i]) != double_bits(bd[i])) return i;
    }
    if (float_bits(a->yaw) != float_bits(b->yaw)) return 6;
    if (float_bits(a->pitch) != float_bits(b->pitch)) return 7;
    if (double_bits(ad[6]) != double_bits(bd[6])) return 8;
    if (a->pose != b->pose) return 9;
    if (a->flags != b->flags) return 10;
    return -1;
}

static void state_field_text(const McPlayerState *s, int field, char *out, size_t size)
{
    switch (field) {
    case 0: snprintf(out, size, "%.17g", s->x); break;
    case 1: snprintf(out, size, "%.17g", s->y); break;
    case 2: snprintf(out, size, "%.17g", s->z); break;
    case 3: snprintf(out, size, "%.17g", s->motion_x); break;
    case 4: snprintf(out, size, "%.17g", s->motion_y); break;
    case 5: snprintf(out, size, "%.17g", s->motion_z); break;
    case 6: snprintf(out, size, "%.9g", (double)s->yaw); break;
    case 7: snprintf(out, size, "%.9g", (double)s->pitch); break;
    case 8: snprintf(out, size, "%.17g", s->fall_distance); break;
    case 9: snprintf(out, size, "%d", (int)s->pose); break;
    default: snprintf(out, size, "0x%x", (unsigned)s->flags); break;
    }
}

static bool settled(const Scenario *s, const Bot *bot, const McPlayerState *state,
    int ticks_since_start)
{
    const uint32_t transient = MC_PLAYER_FLAG_SPRINTING | MC_PLAYER_FLAG_CROUCHING
        | MC_PLAYER_FLAG_SWIMMING | MC_PLAYER_FLAG_FALL_FLYING | MC_PLAYER_FLAG_IN_WATER
        | MC_PLAYER_FLAG_IN_LAVA | MC_PLAYER_FLAG_HORIZONTAL_COLLISION
        | MC_PLAYER_FLAG_MINOR_HORIZONTAL_COLLISION;
    const bool on_ground = (state->flags & MC_PLAYER_FLAG_ON_GROUND) != 0U;
    if (s->require_on_ground && !on_ground) return false;
    if (state->motion_x != 0.0 || state->motion_z != 0.0) return false;
    if (!on_ground && state->motion_y != 0.0) return false;
    if (!s->canonical_settle) return true;
    return ticks_since_start >= 30 && bot->ticks - bot->last_player_packet >= 10U
        && (state->flags & transient) == 0U && state->pose == MC_POSE_STANDING
        && state->fall_distance == 0.0;
}

/* the client has the chunk columns within 16 blocks of the start (the rest
 * of a long arena streams in as the player moves, as for any client) */
static bool start_area_loaded(Bot *bot, const Scenario *s)
{
    const McWorld *world = mc_session_world(bot->session);
    const int32_t x = (int32_t)floor(s->start[0]);
    const int32_t z = (int32_t)floor(s->start[2]);
    for (int32_t dx = -16; dx <= 16; dx += 16) {
        for (int32_t dz = -16; dz <= 16; dz += 16) {
            if (mc_world_get_block(world, x + dx, -64, z + dz) < 0) return false;
        }
    }
    return true;
}

static int count_log_warnings(const Bot *bot)
{
    static const char *const warnings[] = {"moved wrongly", "moved too quickly",
        "lost connection", "was kicked", "Kicking", "Disconnecting"};
    int count = 0;
    const char *line = bot->log;
    while (line != NULL && *line != '\0') {
        const char *eol = strchr(line, '\n');
        const size_t length = eol == NULL ? strlen(line) : (size_t)(eol - line);
        char text[1024];
        snprintf(text, sizeof(text), "%.*s", (int)(length < 1000U ? length : 1000U), line);
        for (size_t i = 0; i < sizeof(warnings) / sizeof(warnings[0]); i++) {
            if (strstr(text, warnings[i]) != NULL) {
                printf("      server log: %s\n", text);
                count++;
                break;
            }
        }
        line = eol == NULL ? NULL : eol + 1;
    }
    return count;
}

static void apply_options(Bot *bot, const Scenario *s)
{
    McLocalPlayer *player = mc_session_player(bot->session);
    (void)mc_local_player_set_option(player, "autoJump", 0);
    (void)mc_local_player_set_option(player, "toggleCrouch", 0);
    (void)mc_local_player_set_option(player, "toggleSprint", 0);
    (void)mc_local_player_set_option(player, "sprintWindow", 7);
    for (size_t i = 0; i < s->option_count; i++) {
        if (!mc_local_player_set_option(player, s->options[i].name, s->options[i].value)) {
            printf("      option %s not modelled by MEDIUM\n", s->options[i].name);
        }
    }
}

/* first packet tick after `after` in a list, 0 if none */
static int32_t first_packet_after(const LivePacket *list, size_t count, int32_t after)
{
    int32_t first = 0;
    for (size_t i = 0; i < count; i++) {
        if (list[i].tick > after && (first == 0 || list[i].tick < first)) first = list[i].tick;
    }
    return first;
}

/* For the next attempt: move each console event so that the first server
 * packet after it can reach the bot on the tick it reached the recording
 * client (the recorder's console path was slower or faster than the bot's
 * direct write, and a block update leaves the server a tick after a
 * teleport does). */
static void shift_events(Scenario *s, const Bot *bot)
{
    for (size_t e = 0; e < s->event_count; e++) {
        LiveEvent *event = &s->events[e];
        if (event->written == 0) continue;
        const int32_t live = first_packet_after(bot->run_packets, bot->run_packet_count,
            event->written);
        const int32_t recorded = first_packet_after(s->fixture_packets,
            s->fixture_packet_count, event->tick);
        if (live == 0 || recorded == 0 || live == recorded) continue;
        int32_t shift = event->shift + recorded - live;
        if (event->tick + shift < 0) shift = -event->tick;
        printf("      console event after tick %d: its first server packet came before "
               "tick %d, recorded before tick %d; next attempt writes it after tick %d\n",
            (int)event->tick, (int)live, (int)recorded, (int)(event->tick + shift));
        event->shift = shift;
    }
}

static void run_scenario(Bot *bot, Scenario *s, Result *r)
{
    char error[1024] = {0};
    memset(r, 0, sizeof(*r));
    r->ticks = s->tick_count;
    snprintf(r->start, sizeof(r->start), "-");
    snprintf(r->fixture, sizeof(r->fixture), "-");
    snprintf(r->final, sizeof(r->final), "-");
    if (s->skip != NULL) {
        r->status = "SKIP";
        snprintf(r->note, sizeof(r->note), "%s", s->skip);
        return;
    }
    r->status = "ERROR";
    if (bot->disconnected || bot->session == NULL) {
        printf("    reconnecting\n");
        if (!bot_connect(bot, error, sizeof(error))) {
            snprintf(r->note, sizeof(r->note), "reconnect failed: %s", error);
            return;
        }
    }
    log_reset(bot);
    /* reset the player and the world state other scenarios may have left */
    char reset[6][256];
    snprintf(reset[0], sizeof(reset[0]), "gamemode survival %s", bot->user);
    snprintf(reset[1], sizeof(reset[1]), "effect clear %s", bot->user);
    snprintf(reset[2], sizeof(reset[2]), "clear %s", bot->user);
    snprintf(reset[3], sizeof(reset[3]), "kill @e[type=!minecraft:player]");
    snprintf(reset[4], sizeof(reset[4]), "attribute %s minecraft:water_movement_efficiency base reset",
        bot->user);
    snprintf(reset[5], sizeof(reset[5]), "time set 1000");
    for (int i = 0; i < 6; i++) {
        if (!bot_command(bot, reset[i], error, sizeof(error))
            && strstr(error, "No entity was found") == NULL) {
            snprintf(r->note, sizeof(r->note), "reset: %s", error);
            return;
        }
    }
    apply_options(bot, s);
    /* stage next to the arena so the chunks load before it is built */
    char x[64], y[64], z[64], yaw[64], pitch[64], command[512];
    fmt_double(x, sizeof(x), s->stage[0]);
    fmt_double(y, sizeof(y), s->stage[1]);
    fmt_double(z, sizeof(z), s->stage[2]);
    snprintf(command, sizeof(command), "tp %s %s %s %s 0.0 0.0", bot->user, x, y, z);
    if (!bot_command(bot, command, error, sizeof(error))) {
        snprintf(r->note, sizeof(r->note), "stage: %s", error);
        return;
    }
    int64_t deadline = now_ms() + 60000;
    for (;;) {
        McPlayerState state;
        bot_state(bot, &state);
        if (fabs(state.x - s->stage[0]) < 0.5 && fabs(state.z - s->stage[2]) < 0.5
            && start_area_loaded(bot, s)) {
            break;
        }
        if (now_ms() > deadline || !bot_idle(bot)) {
            snprintf(r->note, sizeof(r->note), "stage: the player or the chunks did not arrive");
            return;
        }
    }
    for (size_t i = 0; i < s->build.count; i++) {
        if (!bot_command(bot, s->build.items[i], error, sizeof(error))) {
            snprintf(r->note, sizeof(r->note), "build: %s", error);
            return;
        }
    }
    if (!bot_idle_ticks(bot, 10)) {
        snprintf(r->note, sizeof(r->note), "disconnected: %s", bot->disconnect_reason);
        return;
    }
    /* the start teleport */
    fmt_double(x, sizeof(x), s->start[0]);
    fmt_double(y, sizeof(y), s->start[1]);
    fmt_double(z, sizeof(z), s->start[2]);
    fmt_float(yaw, sizeof(yaw), s->start_yaw);
    fmt_float(pitch, sizeof(pitch), s->start_pitch);
    snprintf(command, sizeof(command), "tp %s %s %s %s %s %s", bot->user, x, y, z, yaw,
        pitch);
    const unsigned before = bot->positions;
    if (!console_write(bot, command)) {
        snprintf(r->note, sizeof(r->note), "cannot write the console");
        return;
    }
    deadline = now_ms() + 10000;
    for (;;) {
        /* the state right after the packets: the tick that follows may
         * already move the player (water flow, levitation) */
        McPlayerState seen;
        const bool ticked = bot_idle_seen(bot, &seen);
        if (ticked && bot->positions > before && seen.x == s->start[0]
            && seen.z == s->start[2]) {
            break;
        }
        if (!ticked || now_ms() > deadline) {
            snprintf(r->note, sizeof(r->note), "the start teleport did not arrive");
            return;
        }
    }
    /* from here on every player_position is counted */
    const unsigned counted_from = bot->positions;
    for (size_t i = 0; i < s->after_start.count; i++) {
        if (!bot_command(bot, s->after_start.items[i], error, sizeof(error))) {
            snprintf(r->note, sizeof(r->note), "setup: %s", error);
            return;
        }
    }
    McPlayerState state;
    if (s->settle_on_ground || s->canonical_settle) {
        int waited = 0;
        for (;;) {
            bot_state(bot, &state);
            if (settled(s, bot, &state, waited)) break;
            if (waited >= LIVE_SETTLE_MAX) {
                snprintf(r->note, sizeof(r->note), "did not settle at the start");
                break;
            }
            if (!bot_idle(bot)) {
                snprintf(r->note, sizeof(r->note), "disconnected: %s",
                    bot->disconnect_reason);
                return;
            }
            waited++;
        }
    }
    for (size_t i = 0; i < s->before_run.count; i++) {
        if (!bot_command(bot, s->before_run.items[i], error, sizeof(error))) {
            snprintf(r->note, sizeof(r->note), "setup: %s", error);
            return;
        }
    }
    bot_state(bot, &state);
    bool fixture_ok = true;
    if (s->has_fixture_start) {
        const int field = state_diff(&state, &s->fixture_start);
        if (field < 0) {
            snprintf(r->start, sizeof(r->start), "equal");
        } else {
            char live[64], recorded[64];
            state_field_text(&state, field, live, sizeof(live));
            state_field_text(&s->fixture_start, field, recorded, sizeof(recorded));
            snprintf(r->start, sizeof(r->start), "%s differs", STATE_FIELDS[field]);
            printf("      start %s: live %s, recorded %s\n", STATE_FIELDS[field], live,
                recorded);
            fixture_ok = false;
        }
    }
    /* the scripted ticks */
    bot->in_run = true;
    bot->run_tick = 0;
    free(bot->run_packets);
    bot->run_packets = NULL;
    bot->run_packet_count = 0U;
    bot->entity_spawned = false;
    bool rocket_pinned = false;
    for (size_t e = 0; e < s->event_count; e++) s->events[e].written = 0;
    int first_tick = 0, first_field = -1;
    McPlayerState first_live, first_recorded;
    memset(&first_live, 0, sizeof(first_live));
    memset(&first_recorded, 0, sizeof(first_recorded));
    for (size_t t = 0; t < s->tick_count; t++) {
        if (!bot_tick(bot, &s->inputs[t])) {
            bot->in_run = false;
            snprintf(r->note, sizeof(r->note), "disconnected at tick %zu: %s", t + 1U,
                bot->disconnect_reason);
            return;
        }
        bot_state(bot, &state);
        if (s->fixture_states != NULL && s->fixture_has_state[t] && first_field < 0) {
            const int field = state_diff(&state, &s->fixture_states[t]);
            if (field >= 0) {
                first_tick = (int)t + 1;
                first_field = field;
                first_live = state;
                first_recorded = s->fixture_states[t];
            }
        }
        for (size_t e = 0; e < s->event_count; e++) {
            LiveEvent *event = &s->events[e];
            if (event->written != 0 || event->tick + event->shift > (int32_t)t + 1) continue;
            if (!console_write(bot, event->command)) {
                bot->in_run = false;
                snprintf(r->note, sizeof(r->note), "cannot write the console");
                return;
            }
            event->written = (int32_t)t + 1;
        }
        if (s->rocket_lifetime > 0 && bot->entity_spawned && !rocket_pinned) {
            /* the only entity the scenario spawns is the rocket */
            snprintf(command, sizeof(command),
                "data merge entity @e[type=minecraft:firework_rocket,limit=1] "
                "{LifeTime:%d}", (int)s->rocket_lifetime);
            if (!console_write(bot, command)) {
                bot->in_run = false;
                snprintf(r->note, sizeof(r->note), "cannot write the console");
                return;
            }
            rocket_pinned = true;
        }
    }
    const McPlayerState final_state = state;
    /* idle afterwards: a late correction still counts */
    if (!bot_idle_ticks(bot, LIVE_POST_TICKS)) {
        bot->in_run = false;
        snprintf(r->note, sizeof(r->note), "disconnected after the run: %s",
            bot->disconnect_reason);
        return;
    }
    bot->in_run = false;
    r->teleports = bot->positions - counted_from;
    r->unsolicited = (int)r->teleports - (int)s->expected_teleports;
    if (r->unsolicited < 0) r->unsolicited = 0;
    log_sync(bot);
    r->log_warnings = count_log_warnings(bot);
    if (s->fixture_states != NULL) {
        const int final_field = state_diff(&final_state,
            &s->fixture_states[s->tick_count - 1U]);
        snprintf(r->final, sizeof(r->final), "%s", final_field < 0 ? "equal" : "differs");
        if (first_field < 0) {
            snprintf(r->fixture, sizeof(r->fixture), "equal (%zu ticks)", s->tick_count);
        } else {
            char live[64], recorded[64];
            state_field_text(&first_live, first_field, live, sizeof(live));
            state_field_text(&first_recorded, first_field, recorded, sizeof(recorded));
            printf("      first difference from the O2 trace: tick %d %s live %s "
                   "recorded %s\n", first_tick, STATE_FIELDS[first_field], live, recorded);
            /* the server packets that reached this run on other ticks than
             * in the recording, latest first, up to the first difference */
            char timing[600];
            const int32_t timing_tick = timing_difference(bot->run_packets,
                bot->run_packet_count, s->fixture_packets, s->fixture_packet_count, 1,
                first_tick, true, timing, sizeof(timing));
            if (timing_tick > 0) {
                r->timing = true;
                printf("      server timing: %s\n", timing);
                shift_events(s, bot);
                snprintf(r->fixture, sizeof(r->fixture),
                    "equal to tick %d; server packets on other ticks (tick %d)",
                    first_tick - 1, (int)timing_tick);
            } else {
                snprintf(r->fixture, sizeof(r->fixture), "DIFF tick %d %s", first_tick,
                    STATE_FIELDS[first_field]);
                fixture_ok = false;
            }
        }
    }
    for (size_t i = 0; i < s->cleanup.count; i++) {
        if (!bot_command(bot, s->cleanup.items[i], error, sizeof(error))) {
            printf("      cleanup: %s\n", error);
        }
    }
    const bool pass = r->unsolicited == 0 && r->log_warnings == 0 && fixture_ok
        && r->note[0] == '\0';
    r->status = pass ? "PASS" : "FAIL";
    if (bot->explosions > 0U || bot->velocity_packets > 0U) {
        char extra[128];
        snprintf(extra, sizeof(extra), "%sexplosions %u, velocity packets %u",
            r->note[0] != '\0' ? "; " : "", bot->explosions, bot->velocity_packets);
        strncat(r->note, extra, sizeof(r->note) - strlen(r->note) - 1U);
    }
}

/* ---------------------------------------------------------------- main */

static bool selected(const char *only, const char *name)
{
    if (only == NULL) return true;
    const size_t length = strlen(name);
    const char *p = only;
    while ((p = strstr(p, name)) != NULL) {
        const bool start = p == only || p[-1] == ',';
        const bool end = p[length] == '\0' || p[length] == ',';
        if (start && end) return true;
        p += length;
    }
    return false;
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    const char *port_env = getenv("MC_LOCAL_SERVER_PORT");
    long port = port_env != NULL ? strtol(port_env, NULL, 10) : 25567L;
    const char *user = "PhysBot2";
    const char *server_dir = "tools/live/.work/server";
    const char *o2_dir = "tests/fixtures/physics/o2";
    const char *o1_dir = "tools/physics_oracle/scenarios/o1";
    const char *only = NULL;
    bool list = false;
    for (int i = 1; i < argc; i++) {
        const bool has_value = i + 1 < argc;
        if (strcmp(argv[i], "--host") == 0 && has_value) host = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && has_value) port = strtol(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--user") == 0 && has_value) user = argv[++i];
        else if (strcmp(argv[i], "--server-dir") == 0 && has_value) server_dir = argv[++i];
        else if (strcmp(argv[i], "--o2-dir") == 0 && has_value) o2_dir = argv[++i];
        else if (strcmp(argv[i], "--o1-dir") == 0 && has_value) o1_dir = argv[++i];
        else if (strcmp(argv[i], "--only") == 0 && has_value) only = argv[++i];
        else if (strcmp(argv[i], "--list") == 0) list = true;
        else die("usage: physics_live [--host H] [--port P] [--user NAME] "
                 "[--server-dir DIR] [--o2-dir DIR] [--o1-dir DIR] [--only a,b] [--list]");
    }
    if (port <= 0L || port > 65535L) die("bad port %ld", port);
    setvbuf(stdout, NULL, _IOLBF, 0);
    timing_ids_init();

    /* scenario list: the O2 catalog, then every O1 scenario file */
    Scenario *scenarios = NULL;
    size_t count = 0U;
    char error[1024];
    for (size_t i = 0; i < sizeof(O2_SETUPS) / sizeof(O2_SETUPS[0]); i++) {
        if (!selected(only, O2_SETUPS[i].name)) continue;
        scenarios = xrealloc(scenarios, (count + 1U) * sizeof(Scenario));
        memset(&scenarios[count], 0, sizeof(Scenario));
        if (!load_o2(&scenarios[count], &O2_SETUPS[i], o2_dir, user, error, sizeof(error))) {
            die("%s", error);
        }
        count++;
    }
    DIR *directory = opendir(o1_dir);
    if (directory == NULL) die("cannot open %s", o1_dir);
    char **names = NULL;
    size_t name_count = 0U;
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        const size_t length = strlen(entry->d_name);
        if (length > 4U && strcmp(entry->d_name + length - 4U, ".scn") == 0) {
            names = xrealloc(names, (name_count + 1U) * sizeof(char *));
            names[name_count] = xstrdup(entry->d_name);
            names[name_count][length - 4U] = '\0';
            name_count++;
        }
    }
    closedir(directory);
    if (name_count > 0U) qsort(names, name_count, sizeof(char *), compare_names);
    for (size_t i = 0; i < name_count; i++) {
        if (selected(only, names[i])) {
            scenarios = xrealloc(scenarios, (count + 1U) * sizeof(Scenario));
            memset(&scenarios[count], 0, sizeof(Scenario));
            if (!load_o1(&scenarios[count], o1_dir, names[i], (int)i, user, error,
                    sizeof(error))) {
                die("%s", error);
            }
            count++;
        }
        free(names[i]);
    }
    free(names);
    if (count == 0U) die("no scenario selected");
    if (list) {
        for (size_t i = 0; i < count; i++) {
            printf("%-28s %s %4zu ticks%s%s\n", scenarios[i].name, scenarios[i].source,
                scenarios[i].tick_count, scenarios[i].skip != NULL ? "  skip: " : "",
                scenarios[i].skip != NULL ? scenarios[i].skip : "");
        }
        return 0;
    }

    Bot bot;
    memset(&bot, 0, sizeof(bot));
    bot.host = host;
    bot.port = (uint16_t)port;
    bot.user = user;
    snprintf(bot.fifo, sizeof(bot.fifo), "%s/console.fifo", server_dir);
    snprintf(bot.log_path, sizeof(bot.log_path), "%s/console.log", server_dir);
    struct stat info;
    if (stat(bot.log_path, &info) != 0) {
        die("no server log at %s (start it with tools/live/local_server.py start)",
            bot.log_path);
    }
    bot.log_pos = (long)info.st_size;
    bot_init_ids(&bot);
    printf("physics_live: %s on %s:%ld, %zu scenarios\n", user, host, port, count);
    if (!bot_connect(&bot, error, sizeof(error))) die("connect: %s", error);

    Result *results = xrealloc(NULL, count * sizeof(Result));
    for (size_t i = 0; i < count; i++) {
        printf("[%zu/%zu] %s (%s, %zu ticks)\n", i + 1U, count, scenarios[i].name,
            scenarios[i].source, scenarios[i].tick_count);
        Result *r = &results[i];
        for (int attempt = 1; attempt <= LIVE_TIMING_ATTEMPTS; attempt++) {
            if (attempt > 1) {
                /* every check of the earlier attempt passed, but a server
                 * packet reached the bot on another tick than it reached the
                 * recording client: move the bot's tick clock against the
                 * server's and play the scenario again */
                printf("    attempt %d: bot ticks %d ms later\n", attempt,
                    LIVE_PHASE_STEP_MS);
                bot.next_tick += LIVE_PHASE_STEP_MS;
            }
            bot.explosions = 0U;
            bot.velocity_packets = 0U;
            run_scenario(&bot, &scenarios[i], r);
            printf("    %s: start %s, trace %s, final %s, player_position %u "
                   "(unsolicited %d), log warnings %d%s%s\n", r->status, r->start,
                r->fixture, r->final, r->teleports, r->unsolicited, r->log_warnings,
                r->note[0] != '\0' ? ", " : "", r->note);
            if (attempt > 1) {
                char extra[64];
                snprintf(extra, sizeof(extra), "%sattempt %d", r->note[0] != '\0' ? "; " : "",
                    attempt);
                strncat(r->note, extra, sizeof(r->note) - strlen(r->note) - 1U);
            }
            if (strcmp(r->status, "PASS") != 0 || !r->timing) break;
        }
    }

    int passed = 0, failed = 0, skipped = 0;
    printf("\n| scenario | src | ticks | start vs O2 | ticks vs O2 trace | final vs O2 | "
           "player_position (unsolicited) | log warnings | result |\n");
    printf("|---|---|---|---|---|---|---|---|---|\n");
    for (size_t i = 0; i < count; i++) {
        const Result *r = &results[i];
        if (strcmp(r->status, "PASS") == 0) passed++;
        else if (strcmp(r->status, "SKIP") == 0) skipped++;
        else failed++;
        if (strcmp(r->status, "SKIP") == 0) {
            printf("| %s | %s | %zu | - | - | - | - | - | SKIP: %s |\n", scenarios[i].name,
                scenarios[i].source, r->ticks, r->note);
            continue;
        }
        printf("| %s | %s | %zu | %s | %s | %s | %u (%d) | %d | %s%s%s |\n",
            scenarios[i].name, scenarios[i].source, r->ticks, r->start, r->fixture,
            r->final, r->teleports,
            r->unsolicited, r->log_warnings, r->status, r->note[0] != '\0' ? ": " : "",
            r->note);
    }
    printf("\n%s live physics: %d passed, %d failed, %d skipped (of %zu)\n",
        failed == 0 ? "PASS" : "FAIL", passed, failed, skipped, count);
    if (bot.session != NULL) {
        mc_client_disconnect(mc_session_client(bot.session));
        mc_session_destroy(bot.session);
    }
    for (size_t i = 0; i < count; i++) scenario_free(&scenarios[i]);
    free(scenarios);
    free(results);
    free(bot.log);
    free(bot.run_packets);
    return failed == 0 ? 0 : 1;
}
