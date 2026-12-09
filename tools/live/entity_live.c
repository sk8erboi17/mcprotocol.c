/* entity_live: live check of the MEDIUM 26.3 entity layer (aim at entities,
 * attacks, interaction, push) against a vanilla 26.3 server.
 *
 * A bot built on McSession (protocol 777) joins the local vanilla server run
 * by tools/live/local_server.py, stands on a platform it builds, looks along
 * +z and works on entities the console summons (NoAI villagers):
 *
 * - aim: mc_local_player_pick_entity finds the villager under the crosshair
 *   and mc_world_entity_state reports it where the server put it;
 * - attack: the attack key sends ServerboundAttack (the server's `data get`
 *   shows the damage: bare fist 1, iron sword 6 at full strength) and a
 *   killing blow removes the entity on the client (remove_entities);
 * - cooldown: a second click right after the first is a weak attack
 *   (Player.getAttackStrengthScale), checked against the server's health;
 * - interact: the use key on a villager sends ServerboundInteract and the
 *   server accepts it instead of kicking;
 * - push: an overlapping entity pushes the player (Entity.push) and the
 *   server accepts the movement;
 * - the server log has no "moved wrongly", exception, or kick line.
 *
 * Nothing here is a recording of the real client: the real client needs a
 * desktop session, so the expected values come from the server's own state.
 *
 *     entity_live [--host H] [--port P] [--user NAME] [--server-dir DIR]
 *                 [--only a,b,...] [--list]
 *
 * `make live-entity` starts a fresh server on port 25571, runs this program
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

/* the platform: stone at y = 200; the bot stands on it at its center */
#define PLATFORM_X 105
#define PLATFORM_Y 200
#define PLATFORM_Z 105

static const char *const CASE_NAMES[] = {
    "aim", "attack_fist", "attack_iron_sword", "attack_cooldown", "kill", "interact_villager",
    "push",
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
    bool attack;
    bool use;
    bool first;
} Bot;

__attribute__((format(printf, 1, 2))) static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("entity_live: ", stderr);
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
    input.pitch = 0.0F;
    input.attack = bot->attack;
    input.use = bot->use;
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
        snprintf(marker, sizeof(marker), "entity-live-mark-%ld-%d", (long)getpid(), ++bot->marker);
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

#define ENTITY_SELECTOR "@e[type=minecraft:villager,limit=1,sort=nearest]"

/* the Health of the nearest villager as the server reports it, -1 when there is none */
static double server_health(Bot *bot)
{
    char reply[4096];
    reply[0] = '\0';
    if (!bot_command(bot, "data get entity " ENTITY_SELECTOR " Health", reply, sizeof(reply))) {
        return -1.0;
    }
    const char *marker = strstr(reply, "entity data: ");
    if (marker == NULL) return -1.0;
    return strtod(marker + strlen("entity data: "), NULL);
}

/* a fresh scenario: survival, an empty inventory, the platform, one NoAI villager 3 blocks ahead */
static bool scenario_setup(Bot *bot, const char *tool, const char *nbt)
{
    bool ok = bot_commandf(bot, "gamemode survival %s", bot->user)
        && bot_commandf(bot, "effect clear %s", bot->user)
        && bot_commandf(bot, "clear %s", bot->user)
        && bot_commandf(bot, "execute as @e[type=minecraft:villager] run kill @s")
        && bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:stone", PLATFORM_X - 4,
            PLATFORM_Y, PLATFORM_Z - 4, PLATFORM_X + 4, PLATFORM_Y, PLATFORM_Z + 6)
        && bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:air", PLATFORM_X - 4,
            PLATFORM_Y + 1, PLATFORM_Z - 4, PLATFORM_X + 4, PLATFORM_Y + 4, PLATFORM_Z + 6)
        && bot_teleport(bot, PLATFORM_X + 0.5, PLATFORM_Y + 1.0, PLATFORM_Z + 0.5);
    if (ok && tool != NULL) {
        ok = bot_commandf(bot, "item replace entity %s hotbar.0 with %s", bot->user, tool);
    }
    if (ok) {
        ok = bot_commandf(bot, "summon minecraft:villager %.1f %d %.1f {NoAI:1b,Silent:1b,%s}",
            PLATFORM_X + 0.5, PLATFORM_Y + 1, PLATFORM_Z + 3.0, nbt);
    }
    return ok && bot_ticks(bot, 30);
}

static bool find_target(Bot *bot, McEntityTarget *target)
{
    McError error;
    mc_error_clear(&error);
    return mc_local_player_pick_entity(mc_session_player(bot->session), target, &error)
        && target->hit;
}

static bool click_attack(Bot *bot)
{
    bot->attack = true;
    const bool ok = bot_tick(bot);
    bot->attack = false;
    return ok;
}

static void case_aim(Bot *bot, Totals *totals)
{
    const char *name = "aim";
    McEntityTarget target;
    McEntityState state;
    memset(&state, 0, sizeof(state));
    bool ok = scenario_setup(bot, NULL, "Invulnerable:1b");
    report(totals, ok, name, "scenario set up");
    if (!ok) return;
    const McWorld *world = mc_session_world(bot->session);
    report(totals, find_target(bot, &target), name, "pick: an entity is under the crosshair");
    report(totals, target.hit && mc_world_entity_state(world, target.entity_id, &state)
            && fabs(state.x - (PLATFORM_X + 0.5)) < 0.001 && fabs(state.z - (PLATFORM_Z + 3.0)) < 0.001
            && fabs((double)state.height - 1.95) < 0.001,
        name, "the tracked state is where the server put the villager (height 1.95)");
    report(totals, target.hit && fabs(target.z - (PLATFORM_Z + 2.7)) < 0.01,
        name, "the hit point is on the near face of the box");
}

static void case_attack(Bot *bot, Totals *totals, const char *name, const char *tool, double expected_health)
{
    bool ok = scenario_setup(bot, tool, "Invulnerable:0b,Health:20f");
    report(totals, ok, name, "scenario set up");
    if (!ok) return;
    McEntityTarget target;
    report(totals, find_target(bot, &target), name, "pick: an entity is under the crosshair");
    ok = click_attack(bot) && bot_ticks(bot, 10);
    report(totals, ok, name, "attack click");
    const double health = server_health(bot);
    char what[160];
    snprintf(what, sizeof(what), "the server's health is %.1f (expected %.1f)", health, expected_health);
    report(totals, fabs(health - expected_health) < 0.01, name, what);
    report(totals, !bot->disconnected, name, "not kicked");
}

static void case_cooldown(Bot *bot, Totals *totals)
{
    const char *name = "attack_cooldown";
    bool ok = scenario_setup(bot, "minecraft:iron_sword", "Invulnerable:0b,Health:20f");
    report(totals, ok, name, "scenario set up");
    if (!ok) return;
    McEntityTarget target;
    report(totals, find_target(bot, &target), name, "pick: an entity is under the crosshair");
    McLocalPlayer *player = mc_session_player(bot->session);
    report(totals, mc_local_player_attack_strength(player, 0.0F) == 1.0F, name, "the cooldown is full");
    ok = click_attack(bot);
    const float after_hit = mc_local_player_attack_strength(player, 0.0F);
    ok = ok && bot_ticks(bot, 10);
    const float partway = mc_local_player_attack_strength(player, 0.0F);
    report(totals, ok && after_hit < 0.2F, name, "the click reset the cooldown");
    /* ticker 11 of a 12.5 tick delay (iron sword: attack speed 1.6) */
    report(totals, partway > 0.8F && partway < 1.0F, name, "the cooldown is nearly charged 10 ticks later");
    ok = click_attack(bot) && bot_ticks(bot, 10);
    report(totals, ok, name, "second click at a partial charge");
    /* the server scales the damage by its own cooldown: a weak second hit leaves more than 14 - 6 */
    const double health = server_health(bot);
    char what[160];
    snprintf(what, sizeof(what), "the server's health %.2f: both hits landed, the second one weak", health);
    report(totals, health < 14.0 && health > 8.0, name, what);
}

static void case_kill(Bot *bot, Totals *totals)
{
    const char *name = "kill";
    bool ok = scenario_setup(bot, "minecraft:iron_sword", "Invulnerable:0b,Health:5f");
    report(totals, ok, name, "scenario set up");
    if (!ok) return;
    const McWorld *world = mc_session_world(bot->session);
    McEntityTarget target;
    report(totals, find_target(bot, &target), name, "pick: an entity is under the crosshair");
    const size_t before = mc_world_entity_count(world);
    ok = click_attack(bot) && bot_ticks(bot, 40);
    report(totals, ok, name, "attack click");
    McEntityState state;
    report(totals, !mc_world_entity_state(world, target.entity_id, &state)
            || !state.alive || mc_world_entity_count(world) < before,
        name, "the client no longer tracks the killed villager");
    report(totals, server_health(bot) < 0.0, name, "the server has no villager left");
}

static void case_interact(Bot *bot, Totals *totals)
{
    const char *name = "interact_villager";
    bool ok = scenario_setup(bot, NULL, "Invulnerable:1b");
    report(totals, ok, name, "scenario set up");
    if (!ok) return;
    McEntityTarget target;
    report(totals, find_target(bot, &target), name, "pick: an entity is under the crosshair");
    bot->use = true;
    ok = bot_tick(bot);
    bot->use = false;
    ok = ok && bot_ticks(bot, 20);
    report(totals, ok && !bot->disconnected, name, "the interact packet is accepted (not kicked)");
}

static void case_push(Bot *bot, Totals *totals)
{
    const char *name = "push";
    bool ok = scenario_setup(bot, NULL, "Invulnerable:1b");
    report(totals, ok, name, "scenario set up");
    if (!ok) return;
    /* a second villager overlapping the bot, slightly to the east */
    ok = bot_commandf(bot, "summon minecraft:villager %.2f %d %.2f {NoAI:1b,Silent:1b,Invulnerable:1b}",
        PLATFORM_X + 0.8, PLATFORM_Y + 1, PLATFORM_Z + 0.5);
    McPlayerState before, after;
    mc_local_player_state(mc_session_player(bot->session), &before);
    ok = ok && bot_ticks(bot, 10);
    mc_local_player_state(mc_session_player(bot->session), &after);
    report(totals, ok, name, "overlapping villager summoned");
    report(totals, after.x < before.x - 0.001, name, "the player was pushed west, away from the villager");
    report(totals, !bot->disconnected, name, "not kicked");
}

static bool log_clean(Bot *bot, Totals *totals)
{
    static const char *const BAD[] = {
        "moved wrongly", "moved too quickly", "Exception", "was kicked", "Disconnecting",
    };
    bool clean = true;
    log_sync(bot);
    for (size_t i = 0; bot->log != NULL && i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        const char *found = strstr(bot->log, BAD[i]);
        if (found != NULL) {
            const char *line_start = found;
            while (line_start > bot->log && line_start[-1] != '\n') line_start--;
            const char *line_end = strchr(found, '\n');
            fprintf(stderr, "    server log: %.*s\n",
                (int)(line_end != NULL ? (size_t)(line_end - line_start) : strlen(line_start)), line_start);
            clean = false;
        }
    }
    report(totals, clean, "console.log", "the server log has no 'moved wrongly', exception or kick");
    return clean;
}

static bool wanted(const char *only, const char *name)
{
    return only == NULL || strstr(only, name) != NULL;
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    long port = 25571;
    const char *user = "EntityBot";
    const char *server_dir = "tools/live/.work/entity-live";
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
        for (size_t i = 0; i < sizeof(CASE_NAMES) / sizeof(CASE_NAMES[0]); i++) puts(CASE_NAMES[i]);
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
    printf("entity_live: %s on %s:%ld\n", user, host, port);
    if (!bot_connect(&bot, error, sizeof(error))) die("connect: %s", error);
    if (!bot_commandf(&bot, "op %s", user)) die("op failed");
    Totals totals = {0, 0};
    for (size_t i = 0; i < sizeof(CASE_NAMES) / sizeof(CASE_NAMES[0]); i++) {
        const char *name = CASE_NAMES[i];
        if (!wanted(only, name)) continue;
        printf("[%s]\n", name);
        const int before_failed = totals.failed;
        if (strcmp(name, "aim") == 0) case_aim(&bot, &totals);
        else if (strcmp(name, "attack_fist") == 0) case_attack(&bot, &totals, name, NULL, 19.0);
        else if (strcmp(name, "attack_iron_sword") == 0)
            case_attack(&bot, &totals, name, "minecraft:iron_sword", 14.0);
        else if (strcmp(name, "attack_cooldown") == 0) case_cooldown(&bot, &totals);
        else if (strcmp(name, "kill") == 0) case_kill(&bot, &totals);
        else if (strcmp(name, "interact_villager") == 0) case_interact(&bot, &totals);
        else if (strcmp(name, "push") == 0) case_push(&bot, &totals);
        printf("    %s\n", totals.failed == before_failed ? "PASS" : "FAILED");
        if (bot.disconnected) break;
    }
    log_clean(&bot, &totals);
    printf("entity_live: %d checks passed, %d failed\n", totals.passed, totals.failed);
    if (bot.session != NULL) mc_session_destroy(bot.session);
    free(bot.log);
    return totals.failed == 0 ? 0 : 1;
}
