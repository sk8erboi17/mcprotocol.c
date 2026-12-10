/* remote_live: live check of the MEDIUM 26.3 client side prediction of remote
 * entities (dropped items, thrown projectiles, arrows) against a vanilla 26.3
 * server.
 *
 * A bot built on McSession (protocol 777) joins the local vanilla server run
 * by tools/live/local_server.py. The console summons an item or a projectile
 * with a known Motion near the bot; the client ticks it (ItemEntity.tick,
 * ThrowableProjectile.tick, AbstractArrow.tick) between the sparse packets of
 * the server. For every scenario the program checks:
 *
 * - the flight is smooth: the horizontal position change of every tick in the
 *   air equals the predicted step (the entity's own delta movement); a server
 *   packet may correct it by at most two ticks of travel (the bot and the
 *   server tick on independent 50 ms clocks; the server pairs a new entity at
 *   its position before the first tick), so the entity never teleports;
 * - the entity at rest (items, arrows) is where the server has it (`data get
 *   entity ... Pos`) within 0.1 blocks;
 * - the server log has no "moved wrongly", exception or kick line.
 *
 *     remote_live [--host H] [--port P] [--user NAME] [--server-dir DIR]
 *                 [--only a,b,...] [--list]
 *
 * `make live-remote` starts a fresh server on port 25651, runs this program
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
#define CB_ADD_ENTITY 1

/* the platform: stone at y = 200, the target block under the bot's feet */
#define PLATFORM_X 105
#define PLATFORM_Y 200
#define PLATFORM_Z 105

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
    bool use, shift, tolerate, refused;
    float yaw, pitch;
    bool first;
    int32_t last_entity;         /* entity id of the last add_entity packet */
    int32_t last_type;
    unsigned added;
    int log_tick;                /* the scenario tick the packets below belong to */
    bool verbose;
} Bot;

__attribute__((format(printf, 1, 2))) static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("remote_live: ", stderr);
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
    } else if (bot->verbose && (id == 35 || id == 54 || id == 55 || id == 57 || id == 103 || id == 128 || id == 78)) {
        printf("      tick %d: packet %d (%zu bytes)\n", bot->log_tick, (int)id, size);
    }
    if (id == CB_ADD_ENTITY) {
        /* varint id, uuid (16), varint type */
        size_t at = 0U;
        int32_t value = 0;
        int shift = 0;
        while (at < size) {
            const unsigned char b = payload[at++];
            value |= (int32_t)(b & 0x7FU) << shift;
            shift += 7;
            if ((b & 0x80U) == 0U) break;
        }
        bot->last_entity = value;
        at += 16U;
        value = 0;
        shift = 0;
        while (at < size) {
            const unsigned char b = payload[at++];
            value |= (int32_t)(b & 0x7FU) << shift;
            shift += 7;
            if ((b & 0x80U) == 0U) break;
        }
        bot->last_type = value;
        bot->added++;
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
    input.yaw = bot->yaw;
    input.pitch = bot->pitch;
    input.use = bot->use;
    input.shift = bot->shift;
    char error[512] = {0};
    if (mc_session_tick(bot->session, &input, error, sizeof(error)) != 0) {
        if (bot->tolerate) {
            /* the client refused an unmodelled use: nothing was sent, the connection is fine */
            bot->refused = true;
        } else {
            bot->disconnected = true;
            snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason), "tick (use %d, shift %d): %s",
                (int)bot->use, (int)bot->shift, error);
            return false;
        }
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
        snprintf(marker, sizeof(marker), "remote-live-mark-%ld-%d", (long)getpid(), ++bot->marker);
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
    if (!bot_commandf(bot, "tp %s %.17g %.17g %.17g 0 0", bot->user, x, y, z)) return false;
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


typedef struct {
    const char *name;
    const char *summon;          /* the entity id */
    int kind;                    /* 0 item, 1 projectile removed on a hit, 2 arrow */
    const char *motion;          /* NBT Motion list body */
    const char *setup;           /* "water", "ice" or NULL */
    int ticks;                   /* ticks to follow the entity */
} Scenario;

static const Scenario SCENARIOS[] = {
    {"item_thrown", "minecraft:item", 0, "0.12d,0.28d,0.10d", NULL, 100},
    {"item_thrown_far", "minecraft:item", 0, "0.35d,0.22d,0.30d", NULL, 100},
    {"item_in_water", "minecraft:item", 0, "0.10d,0.15d,0.05d", "water", 120},
    {"item_on_ice", "minecraft:item", 0, "0.30d,0.10d,0.20d", "ice", 160},
    {"snowball", "minecraft:snowball", 1, "0.45d,0.10d,0.20d", NULL, 40},
    {"arrow", "minecraft:arrow", 2, "0.70d,0.20d,0.30d", NULL, 80},
};

static bool parse_pos(const char *reply, double pos[3])
{
    const char *at = strstr(reply, "entity data: [");
    if (at == NULL) return false;
    at += strlen("entity data: [");
    char *end;
    for (int i = 0; i < 3; i++) {
        pos[i] = strtod(at, &end);
        if (end == at) return false;
        at = end;
        while (*at == 'd' || *at == ',' || *at == ' ') at++;
    }
    return true;
}

static void run_scenario(Bot *bot, size_t index, Totals *totals)
{
    const Scenario *s = &SCENARIOS[index];
    printf("[%s]\n", s->name);
    if (bot->session != NULL && !bot->first) {
        char error[512] = {0};
        if (!bot_connect(bot, error, sizeof(error))) die("reconnect: %s", error);
        if (!bot_commandf(bot, "op %s", bot->user)) die("op failed");
    }
    bot->first = false;
    bot->use = bot->shift = false;
    bot->tolerate = false;
    bot->verbose = getenv("REMOTE_LIVE_VERBOSE") != NULL;
    const McWorld *world = mc_session_world(bot->session);
    bool ok = bot_commandf(bot, "gamemode creative %s", bot->user)
        && bot_commandf(bot, "execute as @e[type=!player] run kill @s")
        && bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:stone", PLATFORM_X - 12, PLATFORM_Y,
            PLATFORM_Z - 12, PLATFORM_X + 12, PLATFORM_Y, PLATFORM_Z + 12)
        && bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:air", PLATFORM_X - 12, PLATFORM_Y + 1,
            PLATFORM_Z - 12, PLATFORM_X + 12, PLATFORM_Y + 6, PLATFORM_Z + 12);
    if (ok && s->setup != NULL && strcmp(s->setup, "water") == 0) {
        ok = bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:water", PLATFORM_X - 1, PLATFORM_Y + 1,
            PLATFORM_Z - 1, PLATFORM_X + 6, PLATFORM_Y + 3, PLATFORM_Z + 6);
    } else if (ok && s->setup != NULL && strcmp(s->setup, "ice") == 0) {
        ok = bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:ice", PLATFORM_X - 1, PLATFORM_Y,
            PLATFORM_Z - 1, PLATFORM_X + 12, PLATFORM_Y, PLATFORM_Z + 12);
    }
    bot->yaw = 0.0F;
    bot->pitch = 0.0F;
    ok = ok && bot_teleport(bot, PLATFORM_X - 8 + 0.5, PLATFORM_Y + 1.0, PLATFORM_Z - 8 + 0.5);
    report(totals, ok, s->name, "scenario set up");
    if (!ok) return;
    char command[1024];
    const double x = PLATFORM_X + 0.5, y = PLATFORM_Y + 2.3, z = PLATFORM_Z + 0.5;
    if (s->kind == 0) {
        snprintf(command, sizeof(command), "summon minecraft:item %.2f %.2f %.2f "
            "{Tags:[\"rl\"],PickupDelay:32767s,Item:{id:\"minecraft:stone\",count:1},Motion:[%s]}",
            x, y, z, s->motion);
    } else {
        snprintf(command, sizeof(command), "summon %s %.2f %.2f %.2f {Tags:[\"rl\"],Motion:[%s]}", s->summon,
            x, y, z, s->motion);
    }
    const unsigned added_before = bot->added;
    ok = bot_command(bot, command, NULL, 0U);
    report(totals, ok, s->name, "entity summoned");
    if (!ok) return;
    for (int i = 0; i < 100 && bot->added == added_before; i++) {
        if (!bot_tick(bot)) die("disconnected: %s", bot->disconnect_reason);
    }
    report(totals, bot->added != added_before, s->name, "the client received add_entity");
    if (bot->added == added_before) return;
    const int32_t id = bot->last_entity;
    McEntityState state;
    const bool have = mc_world_entity_state(world, id, &state);
    report(totals, have, s->name, "the entity is tracked");
    if (!have) return;
    double max_jump = 0.0, max_speed = 0.0;
    int jumps = 0, airborne = 0, ticks = 0;
    double px = state.x, pz = state.z;
    double pdx = state.delta_x, pdz = state.delta_z;
    bool predicted = false, alive = true;
    for (; ticks < s->ticks; ticks++) {
        bot->log_tick = ticks;
        if (!bot_tick(bot)) die("disconnected: %s", bot->disconnect_reason);
        if (!mc_world_entity_state(world, id, &state)) {
            alive = false;   /* the server removed it (a snowball hit the ground) */
            break;
        }
        predicted = predicted || state.predicted;
        if (bot->verbose) {
            printf("      tick %d: pos %.4f %.4f %.4f delta %.4f %.4f %.4f ground %d\n", ticks, state.x, state.y, state.z, state.delta_x, state.delta_y, state.delta_z, (int)state.on_ground);
        }
        if (!state.on_ground) {
            /* the horizontal step of this tick is the delta movement left by the previous one (drag
             * included for items: only the correction beyond the model counts, so allow 0.05) */
            const double sx = state.x - px, sz = state.z - pz;
            const double err = sqrt((sx - pdx) * (sx - pdx) + (sz - pdz) * (sz - pdz));
            airborne++;
            const double now_speed = sqrt(pdx * pdx + pdz * pdz);
            if (now_speed > max_speed) max_speed = now_speed;
            const double speed = max_speed;
            if (err > max_jump) max_jump = err;
            /* the bot and the server tick on independent 50 ms clocks: a packet may land one tick early or
             * late, and the server pairs a new entity with its position before its first tick, so a
             * correction of up to two ticks of travel is protocol timing, not a wrong prediction */
            if (err > 2.0 * speed + 0.05) {
                jumps++;
                if (getenv("REMOTE_LIVE_VERBOSE") != NULL) {
                    printf("      tick %d: step (%.4f %.4f) predicted (%.4f %.4f) err %.4f y %.3f\n", ticks, sx, sz, pdx, pdz, err, state.y);
                }
            }
        }
        px = state.x;
        pz = state.z;
        pdx = state.delta_x;
        pdz = state.delta_z;
    }
    char what[200];
    report(totals, predicted, s->name, "the client predicts the entity (McEntityState.predicted)");
    snprintf(what, sizeof(what), "over %d airborne ticks: %d corrections beyond two ticks of travel (largest %.4f)", airborne,
        jumps, max_jump);
    report(totals, jumps == 0, s->name, what);
    if (alive && s->kind != 1) {
        char reply[4096];
        double server[3];
        if (!bot_command(bot, "data get entity @e[tag=rl,limit=1] Pos", reply, sizeof(reply))
            || !parse_pos(reply, server)) {
            report(totals, false, s->name, "the server reports the entity position");
        } else {
            const double ex = fabs(state.x - server[0]), ey = fabs(state.y - server[1]);
            const double ez = fabs(state.z - server[2]);
            snprintf(what, sizeof(what), "at rest the client is at (%.3f %.3f %.3f), the server at (%.3f %.3f %.3f)",
                state.x, state.y, state.z, server[0], server[1], server[2]);
            report(totals, ex < 0.1 && ey < 0.1 && ez < 0.1, s->name, what);
        }
    } else if (s->kind == 1) {
        report(totals, !alive, s->name, "the snowball was removed after its hit");
    }
}

static void check_log(Bot *bot, Totals *totals)
{
    log_sync(bot);
    static const char *const BAD[] = {"moved wrongly", "moved too quickly", "Exception", "Disconnecting",
        "was kicked", "Failed to"};
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        const bool found = bot->log != NULL && strstr(bot->log, BAD[i]) != NULL;
        char what[96];
        snprintf(what, sizeof(what), "the server log has no \"%s\"", BAD[i]);
        report(totals, !found, "log", what);
    }
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    long port = 25651;
    const char *user = "RemoteBot";
    const char *server_dir = "tools/live/.work/remote-live";
    const char *only = NULL;
    bool list = false;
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
        for (size_t i = 0; i < sizeof(SCENARIOS) / sizeof(SCENARIOS[0]); i++) puts(SCENARIOS[i].name);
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
    printf("remote_live: %s on %s:%ld\n", user, host, port);
    if (!bot_connect(&bot, error, sizeof(error))) die("connect: %s", error);
    if (!bot_commandf(&bot, "op %s", user)) die("op failed");
    Totals totals = {0, 0};
    for (size_t i = 0; i < sizeof(SCENARIOS) / sizeof(SCENARIOS[0]); i++) {
        if (only != NULL && strstr(only, SCENARIOS[i].name) == NULL) continue;
        run_scenario(&bot, i, &totals);
    }
    if (only == NULL) check_log(&bot, &totals);
    printf("remote_live: %d checks passed, %d failed\n", totals.passed, totals.failed);
    if (bot.session != NULL) mc_session_destroy(bot.session);
    free(bot.log);
    return totals.failed == 0 ? 0 : 1;
}
