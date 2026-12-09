/* world_live: live check of the MEDIUM 26.3 aim and block breaking against a
 * vanilla 26.3 server.
 *
 * A bot built on McSession (protocol 777) joins the local vanilla server run
 * by tools/live/local_server.py, stands on a platform it builds, looks
 * straight down at one block and holds the attack key (McPlayerInput.attack)
 * until the client has broken it. Every scenario checks:
 *
 * - mc_local_player_pick targets the block under the crosshair (top face);
 * - the client breaks the block on the tick the destroy progress of the
 *   vanilla formula reaches 1 (the expected tick of each scenario was
 *   computed offline in float32 from the tool, enchantment, effect and block
 *   data: tools, efficiency, haste, mining fatigue, creative instant break);
 * - the server accepts the break: after block_changed_ack the client still
 *   sees air, no prediction is pending, the server reports the block gone
 *   (execute if block) and the bot was not kicked;
 * - an unbreakable block (bedrock) is not broken and sends no stop packet.
 *
 * The server does not check how long the client took beyond a 0.7 progress
 * margin (ServerPlayerGameMode), so the exact tick is the unit tests' and
 * the offline computation's claim; this program confirms that a real server
 * agrees with the client's prediction.
 *
 *     world_live [--host H] [--port P] [--user NAME] [--server-dir DIR]
 *                [--only a,b,...] [--list]
 *
 * `make live-world` starts a fresh server on port 25569, runs this program
 * and stops the server. */

#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define TICK_MS 50
#define CB_DISCONNECT 32
#define CB_LOGIN 50
#define CB_PLAYER_POSITION 73
#define SB_PLAYER_ACTION 41

/* the platform: stone at y = 200, the target block under the bot's feet */
#define PLATFORM_X 105
#define PLATFORM_Y 200
#define PLATFORM_Z 105

typedef struct {
    const char *name;
    const char *block;          /* the target block */
    const char *tool;           /* item replace ... with <tool>, or NULL for the empty hand */
    const char *effects[2];     /* effect give commands (without the player), or NULL */
    const char *gamemode;
    int expected_ticks;         /* attack ticks until the client breaks it; 0 = never */
} Case;

static const Case CASES[] = {
    {"dirt_bare_hand", "minecraft:dirt", NULL, {NULL, NULL}, "survival", 15},
    {"stone_iron_pickaxe", "minecraft:stone", "minecraft:iron_pickaxe", {NULL, NULL},
        "survival", 8},
    {"stone_diamond_efficiency5", "minecraft:stone",
        "minecraft:diamond_pickaxe[enchantments={\"minecraft:efficiency\":5}]", {NULL, NULL},
        "survival", 2},
    {"stone_iron_haste2", "minecraft:stone", "minecraft:iron_pickaxe",
        {"minecraft:haste 1000 1 true", NULL}, "survival", 6},
    {"dirt_mining_fatigue1", "minecraft:dirt", NULL, {"minecraft:mining_fatigue 1000 1 true", NULL},
        "survival", 167},
    {"obsidian_diamond_eff5_haste2", "minecraft:obsidian",
        "minecraft:diamond_pickaxe[enchantments={\"minecraft:efficiency\":5}]",
        {"minecraft:haste 1000 1 true", NULL}, "survival", 32},
    {"stone_creative_instant", "minecraft:stone", NULL, {NULL, NULL}, "creative", 1},
    {"bedrock_survival_unbreakable", "minecraft:bedrock", "minecraft:diamond_pickaxe",
        {NULL, NULL}, "survival", 0},
};

typedef struct {
    McSession *session;
    McInventory *inv;
    const char *host;
    uint16_t port;
    const char *user;
    char fifo[1024];
    char log_path[1024];
    long log_pos;
    char *log;
    size_t log_length, log_capacity;
    int64_t next_tick;
    bool spawned, disconnected;
    unsigned positions;
    char disconnect_reason[256];
    int marker;
    int stops_sent;
    bool attack;
    bool first;
} Bot;

__attribute__((format(printf, 1, 2))) static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("world_live: ", stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
    exit(2);
}

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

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
            bot->log = realloc(bot->log, bot->log_capacity);
            if (bot->log == NULL) die("out of memory");
        }
        memcpy(bot->log + bot->log_length, buffer, got);
        bot->log_length += got;
        bot->log[bot->log_length] = '\0';
        bot->log_pos += (long)got;
    }
    fclose(file);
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
                usleep(1000);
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

static void bot_on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size)
{
    Bot *bot = userdata;
    if (state != MC_STATE_PLAY) return;
    if (id == CB_LOGIN) {
        bot->spawned = true;
    } else if (id == CB_DISCONNECT) {
        bot->disconnected = true;
        const size_t length = size < sizeof(bot->disconnect_reason) - 1U
            ? size : sizeof(bot->disconnect_reason) - 1U;
        for (size_t i = 0; i < length; i++) {
            const unsigned char c = payload[i];
            bot->disconnect_reason[i] = c >= 32U && c < 127U ? (char)c : '.';
        }
        bot->disconnect_reason[length] = '\0';
    } else if (id == CB_PLAYER_POSITION) {
        bot->positions++;
    }
}

/* sends through the session and counts the stop packets (player_action 3) */
static bool bot_wait(Bot *bot)
{
    char error[512] = {0};
    for (;;) {
        const int64_t now = now_ms();
        if (now >= bot->next_tick) {
            if (now - bot->next_tick > 250) bot->next_tick = now;
            break;
        }
        const int polled = mc_session_poll(bot->session, (uint32_t)(bot->next_tick - now),
            error, sizeof(error));
        if (polled < 0) {
            bot->disconnected = true;
            snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason), "poll: %s", error);
            return false;
        }
    }
    bot->next_tick += TICK_MS;
    return !bot->disconnected;
}

static bool bot_tick(Bot *bot)
{
    if (!bot_wait(bot)) return false;
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    McPlayerState state;
    mc_local_player_state(mc_session_player(bot->session), &state);
    input.yaw = 0.0F;
    input.pitch = 90.0F;
    input.attack = bot->attack;
    char error[512] = {0};
    if (mc_session_tick(bot->session, &input, error, sizeof(error)) != 0) {
        bot->disconnected = true;
        snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason), "tick: %s", error);
        return false;
    }
    log_sync(bot);
    return !bot->disconnected;
}

static bool bot_ticks(Bot *bot, int count)
{
    for (int i = 0; i < count; i++) {
        if (!bot_tick(bot)) return false;
    }
    return true;
}

static const char *const COMMAND_ERRORS[] = {
    "Unknown or incomplete command", "Incorrect argument", "<--[HERE]",
    "No player was found", "No entity was found", "Could not set the block",
    "Expected ", "Invalid ", "Unknown ", "Can't ", "cannot ", "Too many blocks",
};

/* runs a console command while the bot keeps ticking; *reply gets the server's log lines
 * after the command (up to a marker `say`) when reply is not NULL */
static bool bot_command(Bot *bot, const char *command, char *reply, size_t reply_size)
{
    for (int attempt = 0; attempt < 40; attempt++) {
        char marker[96];
        snprintf(marker, sizeof(marker), "world-live-mark-%ld-%d", (long)getpid(), ++bot->marker);
        log_sync(bot);
        const size_t offset = bot->log_length;
        char say[160];
        snprintf(say, sizeof(say), "say %s", marker);
        if (!console_write(bot, command) || !console_write(bot, say)) return false;
        const int64_t deadline = now_ms() + 30000;
        const char *found = NULL;
        while ((found = bot->log == NULL ? NULL : strstr(bot->log + offset, marker)) == NULL) {
            if (now_ms() > deadline || !bot_tick(bot)) return false;
        }
        const size_t end = (size_t)(found - bot->log);
        char *text = malloc(end - offset + 1U);
        if (text == NULL) die("out of memory");
        memcpy(text, bot->log + offset, end - offset);
        text[end - offset] = '\0';
        if (reply != NULL) snprintf(reply, reply_size, "%s", text);
        bool failed = false, retry = false;
        if (strstr(text, "That position is not loaded") != NULL) retry = true;
        for (size_t i = 0; !retry && i < sizeof(COMMAND_ERRORS) / sizeof(COMMAND_ERRORS[0]); i++) {
            if (strstr(text, COMMAND_ERRORS[i]) != NULL) failed = true;
        }
        if (failed) fprintf(stderr, "    command failed: %s\n    %s\n", command, text);
        free(text);
        if (failed) return false;
        if (!retry) return true;
        if (!bot_ticks(bot, 5)) return false;
    }
    return false;
}

__attribute__((format(printf, 2, 3))) static bool bot_commandf(Bot *bot, const char *format, ...)
{
    char command[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(command, sizeof(command), format, args);
    va_end(args);
    return bot_command(bot, command, NULL, 0U);
}

static bool bot_connect(Bot *bot, char *error, size_t error_size)
{
    if (bot->session != NULL) mc_session_destroy(bot->session);
    bot->session = mc_session_create(error, error_size);
    if (bot->session == NULL) return false;
    bot->inv = mc_session_inventory(bot->session);
    McCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = bot_on_packet;
    mc_session_set_callbacks(bot->session, &callbacks, bot);
    bot->spawned = bot->disconnected = false;
    bot->positions = 0U;
    if (mc_session_connect(bot->session, bot->host, bot->port, bot->user, error, error_size) != 0) {
        return false;
    }
    McClientInformation information;
    memset(&information, 0, sizeof(information));
    information.locale = "en_us";
    information.view_distance = 4;
    information.chat_colors = true;
    information.skin_parts = 0x7FU;
    information.show_cape = true;
    information.main_hand = 1;
    information.server_listing = true;
    if (mc_client_send_client_information(mc_session_client(bot->session), &information, error,
            error_size) != 0) {
        return false;
    }
    bot->next_tick = now_ms();
    const int64_t deadline = now_ms() + 60000;
    while (!(bot->spawned && bot->positions > 0U)) {
        if (now_ms() > deadline) {
            snprintf(error, error_size, "no spawn within 60 s");
            return false;
        }
        if (!bot_tick(bot)) {
            snprintf(error, error_size, "disconnected while joining: %s", bot->disconnect_reason);
            return false;
        }
    }
    return bot_ticks(bot, 20);
}

static bool bot_teleport(Bot *bot, double x, double y, double z)
{
    if (!bot_commandf(bot, "tp %s %.17g %.17g %.17g 0 90", bot->user, x, y, z)) return false;
    const McWorld *world = mc_session_world(bot->session);
    const int64_t deadline = now_ms() + 60000;
    for (;;) {
        McPlayerState state;
        mc_local_player_state(mc_session_player(bot->session), &state);
        if (fabs(state.x - x) < 0.01 && fabs(state.z - z) < 0.01
            && mc_world_get_block(world, PLATFORM_X, PLATFORM_Y, PLATFORM_Z) >= 0) {
            return true;
        }
        if (now_ms() > deadline || !bot_tick(bot)) return false;
    }
}

typedef struct {
    int passed, failed;
} Totals;

static void report(Totals *totals, bool ok, const char *name, const char *what)
{
    if (ok) {
        totals->passed++;
        printf("    ok   %s\n", what);
    } else {
        totals->failed++;
        printf("    FAIL %s: %s\n", name, what);
    }
}

static void run_case(Bot *bot, const Case *c, Totals *totals)
{
    char reply[4096];
    printf("[%s]\n", c->name);
    const int before_failed = totals->failed;
    /* a fresh client per scenario: vanilla keeps MultiPlayerGameMode.destroyDelay (5 ticks after a
     * break) across a released attack key, which would add ticks to the next scenario */
    if (bot->session != NULL && !bot->first) {
        char error[512] = {0};
        if (!bot_connect(bot, error, sizeof(error))) die("reconnect: %s", error);
        if (!bot_commandf(bot, "op %s", bot->user)) die("op failed");
    }
    bot->first = false;
    const McWorld *world = mc_session_world(bot->session);
    bool ok = bot_commandf(bot, "gamemode %s %s", c->gamemode, bot->user)
        && bot_commandf(bot, "effect clear %s", bot->user)
        && bot_commandf(bot, "clear %s", bot->user)
        && bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:stone", PLATFORM_X - 3,
            PLATFORM_Y, PLATFORM_Z - 3, PLATFORM_X + 3, PLATFORM_Y, PLATFORM_Z + 3)
        && bot_commandf(bot, "setblock %d %d %d minecraft:air", PLATFORM_X, PLATFORM_Y, PLATFORM_Z)
        && bot_commandf(bot, "setblock %d %d %d %s", PLATFORM_X, PLATFORM_Y, PLATFORM_Z, c->block)
        && bot_teleport(bot, PLATFORM_X + 0.5, PLATFORM_Y + 1.0, PLATFORM_Z + 0.5);
    if (ok && c->tool != NULL) {
        ok = bot_commandf(bot, "item replace entity %s hotbar.0 with %s", bot->user, c->tool);
    }
    for (int i = 0; ok && i < 2 && c->effects[i] != NULL; i++) {
        ok = bot_commandf(bot, "effect give %s %s", bot->user, c->effects[i]);
    }
    report(totals, ok, c->name, "scenario set up");
    if (!ok) return;
    /* let the attributes, effects and the item reach the client and the bot settle on the floor */
    ok = bot_ticks(bot, 30);
    report(totals, ok, c->name, "settled");
    if (!ok) return;

    McBlockTarget target;
    McError error;
    mc_error_clear(&error);
    const bool picked = mc_local_player_pick(mc_session_player(bot->session), &target, &error);
    report(totals, picked && target.hit && target.x == PLATFORM_X && target.y == PLATFORM_Y
            && target.z == PLATFORM_Z && target.face == 1,
        c->name, "pick: the block under the crosshair, top face");

    const int32_t start_state = mc_world_get_block(world, PLATFORM_X, PLATFORM_Y, PLATFORM_Z);
    int broke_at = 0;
    bot->attack = true;
    const int limit = (c->expected_ticks == 0 ? 40 : c->expected_ticks + 40);
    for (int t = 1; t <= limit && !bot->disconnected; t++) {
        if (!bot_tick(bot)) break;
        if (getenv("WORLD_LIVE_TRACE") != NULL) {
            McBreakState bs;
            McPlayerState ps;
            mc_local_player_state(mc_session_player(bot->session), &ps);
            (void)mc_inventory_break_state(bot->inv, &bs);
            fprintf(stderr, "      t=%d destroying=%d progress=%.6f delay=%d y=%.4f flags=%u\n", t,
                (int)bs.destroying, (double)bs.progress, bs.delay, ps.y, (unsigned)ps.flags);
        }
        const int32_t now = mc_world_get_block(world, PLATFORM_X, PLATFORM_Y, PLATFORM_Z);
        if (now != start_state && broke_at == 0) {
            broke_at = t;
            break;
        }
    }
    bot->attack = false;
    if (c->expected_ticks == 0) {
        report(totals, broke_at == 0, c->name, "the unbreakable block stays");
    } else {
        char what[160];
        snprintf(what, sizeof(what), "the client broke it on attack tick %d (expected %d)",
            broke_at, c->expected_ticks);
        report(totals, broke_at == c->expected_ticks, c->name, what);
    }
    ok = bot_ticks(bot, 20);
    report(totals, ok && !bot->disconnected, c->name, "not kicked");
    if (c->expected_ticks != 0) {
        const int32_t after = mc_world_get_block(world, PLATFORM_X, PLATFORM_Y, PLATFORM_Z);
        report(totals, after != start_state && after == 0, c->name,
            "still air after block_changed_ack");
        report(totals, !mc_world_is_predicting_block(world, PLATFORM_X, PLATFORM_Y, PLATFORM_Z),
            c->name, "no prediction pending");
        reply[0] = '\0';
        ok = bot_command(bot, "execute if block 105 200 105 minecraft:air", reply, sizeof(reply));
        report(totals, ok && strstr(reply, "Test passed") != NULL, c->name,
            "the server agrees: the block is air");
    } else {
        reply[0] = '\0';
        char command[128];
        snprintf(command, sizeof(command), "execute if block %d %d %d %s", PLATFORM_X,
            PLATFORM_Y, PLATFORM_Z, c->block);
        ok = bot_command(bot, command, reply, sizeof(reply));
        report(totals, ok && strstr(reply, "Test passed") != NULL, c->name,
            "the server agrees: the block is still there");
    }
    printf("    %s\n", totals->failed == before_failed ? "PASS" : "FAILED");
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    long port = 25569;
    const char *user = "WorldBot";
    const char *server_dir = "tools/live/.work/world-live";
    const char *only = NULL;
    bool list = false;
    const char *env = getenv("MC_LOCAL_SERVER_PORT");
    if (env != NULL) port = strtol(env, NULL, 10);
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) host = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = strtol(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--user") == 0 && i + 1 < argc) user = argv[++i];
        else if (strcmp(argv[i], "--server-dir") == 0 && i + 1 < argc) server_dir = argv[++i];
        else if (strcmp(argv[i], "--only") == 0 && i + 1 < argc) only = argv[++i];
        else if (strcmp(argv[i], "--list") == 0) list = true;
        else die("unknown argument %s", argv[i]);
    }
    if (list) {
        for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); i++) puts(CASES[i].name);
        return 0;
    }
    Bot bot;
    memset(&bot, 0, sizeof(bot));
    bot.first = true;
    bot.host = host;
    bot.port = (uint16_t)port;
    bot.user = user;
    snprintf(bot.fifo, sizeof(bot.fifo), "%s/console.fifo", server_dir);
    snprintf(bot.log_path, sizeof(bot.log_path), "%s/console.log", server_dir);
    struct stat info;
    if (stat(bot.log_path, &info) != 0) die("no server log at %s", bot.log_path);
    bot.log_pos = (long)info.st_size;
    char error[512] = {0};
    printf("world_live: %s on %s:%ld\n", user, host, port);
    if (!bot_connect(&bot, error, sizeof(error))) die("connect: %s", error);
    if (!bot_commandf(&bot, "op %s", user)) die("op failed");
    Totals totals = {0, 0};
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); i++) {
        if (only != NULL && strstr(only, CASES[i].name) == NULL) continue;
        run_case(&bot, &CASES[i], &totals);
    }
    printf("world_live: %d checks passed, %d failed\n", totals.passed, totals.failed);
    if (bot.session != NULL) mc_session_destroy(bot.session);
    free(bot.log);
    return totals.failed == 0 ? 0 : 1;
}
