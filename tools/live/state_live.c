/* state_live: live check of the MEDIUM client state (chat, commands, tab list,
 * scoreboard, teams, boss bars, titles, advancements, statistics, maps) against
 * a vanilla 26.3 server.
 *
 * Two bots built on McSession (protocol 777) join the local vanilla server run
 * by tools/live/local_server.py. The server console (the FIFO of local_server.py)
 * creates the scoreboard objective, the team, the boss bar, the titles, grants an
 * advancement and so on, and every scenario checks what the bots' McClientState
 * holds afterwards:
 *
 *   chat         a message sent by one bot reaches the other as a player chat line
 *   command      a command sent through mc_session_send_chat runs on the server
 *   suggestions  tab_complete is answered with the gamemode names
 *   tab          both bots are on each other's tab list, game mode changes arrive,
 *                a leaving bot is removed
 *   scoreboard   objective, score and sidebar slot
 *   teams        team prefix and members, and the tab list name with the prefix
 *   bossbar      name, colour, style and progress of a console boss bar
 *   title        title, subtitle and action bar
 *   advancement  the tree arrives, a granted advancement is done, the tab is opened
 *   stats        client_command REQUEST_STATS is answered with award_stats
 *   map          an empty map is used, the filled map arrives as map_item_data
 *
 * The server console.log must have no "moved wrongly", exception or kick line.
 * Server links and resource pack prompts cannot be provoked on a vanilla server
 * without a plugin: they are covered by the trace tests only.
 *
 *     state_live [--host H] [--port P] [--server-dir DIR] [--only a,b,...] [--list]
 *
 * `make live-state` starts a fresh server on port 25572, runs this program and
 * stops the server. */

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
#define SB_USE_ITEM 67

typedef struct {
    McSession *session;
    const char *user;
    int64_t next_tick;
    bool spawned, disconnected, reported;
    unsigned positions;
    char reason[256];
} Bot;

typedef struct {
    Bot bots[2];
    const char *host;
    uint16_t port;
    char fifo[1024];
    char log_path[1024];
    long log_pos;
    char *log;
    size_t log_length, log_capacity;
    int marker;
    int passed, failed;
} Env;

__attribute__((format(printf, 1, 2))) static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("state_live: ", stderr);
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

static void log_sync(Env *env)
{
    FILE *file = fopen(env->log_path, "rb");
    if (file == NULL) return;
    if (fseek(file, env->log_pos, SEEK_SET) != 0) { fclose(file); return; }
    char buffer[65536];
    size_t got;
    while ((got = fread(buffer, 1U, sizeof(buffer), file)) > 0U) {
        if (env->log_length + got + 1U > env->log_capacity) {
            env->log_capacity = (env->log_length + got + 1U) * 2U;
            env->log = realloc(env->log, env->log_capacity);
            if (env->log == NULL) die("out of memory");
        }
        memcpy(env->log + env->log_length, buffer, got);
        env->log_length += got;
        env->log[env->log_length] = '\0';
        env->log_pos += (long)got;
    }
    fclose(file);
}

static bool console_write(Env *env, const char *command)
{
    const int fd = open(env->fifo, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return false;
    char line[2048];
    const int length = snprintf(line, sizeof(line), "%s\n", command);
    bool ok = length > 0 && (size_t)length < sizeof(line);
    size_t written = 0U;
    while (ok && written < (size_t)length) {
        const ssize_t n = write(fd, line + written, (size_t)length - written);
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) { usleep(1000); continue; }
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
    if (getenv("STATE_LIVE_TRACE") != NULL) fprintf(stderr, "      [%s] %d/%d (%zu)\n", bot->user, (int)state, (int)id, size);
    if (state != MC_STATE_PLAY) return;
    if (id == CB_LOGIN) {
        bot->spawned = true;
    } else if (id == CB_DISCONNECT) {
        bot->disconnected = true;
        const size_t length = size < sizeof(bot->reason) - 1U ? size : sizeof(bot->reason) - 1U;
        for (size_t i = 0U; i < length; i++) {
            bot->reason[i] = payload[i] >= 32U && payload[i] < 127U ? (char)payload[i] : '.';
        }
        bot->reason[length] = '\0';
    } else if (id == CB_PLAYER_POSITION) {
        bot->positions++;
    }
}

/* one client tick of every connected bot, then the server log */
static bool pump(Env *env)
{
    for (int i = 0; i < 2; i++) {
        Bot *bot = &env->bots[i];
        if (bot->session == NULL || bot->disconnected) continue;
        char error[512] = {0};
        bool drained = false;
        for (;;) {
            const int64_t now = now_ms();
            if (now >= bot->next_tick && drained) {
                if (now - bot->next_tick > 250) bot->next_tick = now;
                break;
            }
            const uint32_t wait = now >= bot->next_tick ? 0U : (uint32_t)(bot->next_tick - now);
            drained = true;
            if (mc_session_poll(bot->session, wait, error, sizeof(error)) < 0) {
                bot->disconnected = true;
                snprintf(bot->reason, sizeof(bot->reason), "poll: %s", error);
                break;
            }
        }
        bot->next_tick += TICK_MS;
        if (bot->disconnected) continue;
        McPlayerInput input;
        memset(&input, 0, sizeof(input));
        if (mc_session_tick(bot->session, &input, error, sizeof(error)) != 0) {
            bot->disconnected = true;
            snprintf(bot->reason, sizeof(bot->reason), "tick: %s", error);
        }
    }
    for (int i = 0; i < 2; i++) {
        Bot *bot = &env->bots[i];
        if (bot->session != NULL && bot->disconnected && !bot->reported) {
            bot->reported = true;
            fprintf(stderr, "    bot %s lost the connection: %s\n", bot->user, bot->reason);
        }
    }
    log_sync(env);
    return true;
}

#define WAIT(env, expr, ms) \
    __extension__ ({ const int64_t wait_deadline = now_ms() + (ms); bool wait_ok = (expr); \
       while (!wait_ok && now_ms() < wait_deadline) { pump(env); wait_ok = (expr); } wait_ok; })

static const char *const COMMAND_ERRORS[] = {
    "Unknown or incomplete command", "Incorrect argument", "<--[HERE]", "No player was found",
    "No entity was found", "Expected ", "Invalid ", "Unknown ", "Can't ", "cannot ",
};

/* runs a console command while the bots keep ticking */
static bool command(Env *env, const char *text)
{
    char marker[96];
    snprintf(marker, sizeof(marker), "state-live-mark-%ld-%d", (long)getpid(), ++env->marker);
    log_sync(env);
    const size_t offset = env->log_length;
    char say[160];
    snprintf(say, sizeof(say), "say %s", marker);
    if (!console_write(env, text) || !console_write(env, say)) return false;
    const int64_t deadline = now_ms() + 30000;
    const char *found = NULL;
    while ((found = env->log == NULL ? NULL : strstr(env->log + offset, marker)) == NULL) {
        if (now_ms() > deadline) return false;
        pump(env);
    }
    const size_t end = (size_t)(found - env->log);
    char *reply = malloc(end - offset + 1U);
    if (reply == NULL) die("out of memory");
    memcpy(reply, env->log + offset, end - offset);
    reply[end - offset] = '\0';
    bool failed = false;
    for (size_t i = 0U; i < sizeof(COMMAND_ERRORS) / sizeof(COMMAND_ERRORS[0]); i++) {
        if (strstr(reply, COMMAND_ERRORS[i]) != NULL) failed = true;
    }
    if (failed) fprintf(stderr, "    command failed: %s\n    %s\n", text, reply);
    free(reply);
    return !failed;
}

__attribute__((format(printf, 2, 3))) static bool commandf(Env *env, const char *format, ...)
{
    char text[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    return command(env, text);
}

static bool connect_bot(Env *env, Bot *bot, char *error, size_t error_size)
{
    if (bot->session != NULL) mc_session_destroy(bot->session);
    bot->session = mc_session_create(error, error_size);
    if (bot->session == NULL) return false;
    McCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = bot_on_packet;
    mc_session_set_callbacks(bot->session, &callbacks, bot);
    bot->spawned = bot->disconnected = bot->reported = false;
    bot->positions = 0U;
    if (mc_session_connect(bot->session, env->host, env->port, bot->user, error, error_size) != 0) return false;
    McClientInformation information;
    memset(&information, 0, sizeof(information));
    information.locale = "en_us";
    information.view_distance = 4;
    information.chat_colors = true;
    information.skin_parts = 0x7FU;
    information.show_cape = true;
    information.main_hand = 1;
    information.server_listing = true;
    if (mc_client_send_client_information(mc_session_client(bot->session), &information, error, error_size) != 0) return false;
    bot->next_tick = now_ms();
    if (!WAIT(env, bot->spawned && bot->positions > 0U, 60000)) {
        snprintf(error, error_size, "no spawn within 60 s (%s)", bot->reason);
        return false;
    }
    for (int i = 0; i < 20; i++) pump(env);
    return !bot->disconnected;
}

static void report(Env *env, bool ok, const char *what)
{
    if (ok) { env->passed++; printf("    ok   %s\n", what); }
    else { env->failed++; printf("    FAIL %s\n", what); }
}

#define CHECK(env, cond, what) report((env), (cond), what)

static McClientState *state_of(Env *env, int bot)
{
    return mc_session_state(env->bots[bot].session);
}

static bool find_chat(const McClientState *state, const char *needle, McChatLine *line)
{
    const size_t count = mc_client_state_chat_count(state);
    for (size_t i = 0U; i < count; i++) {
        McChatLine candidate;
        if (mc_client_state_chat_line(state, i, &candidate) && strstr(candidate.text, needle) != NULL) {
            *line = candidate;
            return true;
        }
    }
    return false;
}

static bool has_player(const McClientState *state, const char *name, McPlayerEntry *entry)
{
    const size_t count = mc_client_state_player_count(state);
    for (size_t i = 0U; i < count; i++) {
        McPlayerEntry candidate;
        if (mc_client_state_player_at(state, i, &candidate) && strcmp(candidate.name, name) == 0) {
            *entry = candidate;
            return true;
        }
    }
    return false;
}

static void scenario_chat(Env *env)
{
    char error[256] = {0};
    McChatLine line;
    CHECK(env, mc_session_send_chat(env->bots[0].session, "hello from the bot", error, sizeof(error)),
        "mc_session_send_chat accepted a plain message");
    CHECK(env, WAIT(env, find_chat(state_of(env, 1), "hello from the bot", &line), 10000),
        "the other bot received the chat line");
    if (find_chat(state_of(env, 1), "hello from the bot", &line)) {
        CHECK(env, line.kind == MC_CHAT_LINE_PLAYER, "it is a player chat line");
        CHECK(env, strcmp(line.sender, "StateBot") == 0, "the sender is StateBot");
        CHECK(env, strcmp(line.text, "<StateBot> hello from the bot") == 0, "decorated as <StateBot> hello from the bot");
        CHECK(env, strcmp(line.chat_type, "minecraft:chat") == 0, "chat type minecraft:chat");
    }
    CHECK(env, WAIT(env, find_chat(state_of(env, 0), "hello from the bot", &line), 5000),
        "the sender sees its own line (server echo)");
}

static void scenario_command(Env *env)
{
    char error[256] = {0};
    McChatLine line;
    if (!commandf(env, "op StateBot")) die("op failed");
    CHECK(env, mc_client_state_has_commands(state_of(env, 0)), "declare_commands arrived");
    bool valid = false, signable = false;
    /* op makes the server resend the command tree with the operator commands */
    (void)WAIT(env, (mc_client_state_command_parse(state_of(env, 0), "say via command", &valid, &signable), valid), 10000);
    printf("    parse: valid %d signable %d\n", valid ? 1 : 0, signable ? 1 : 0);
    CHECK(env, valid && signable, "\"say ...\" parses and has a signable argument");
    CHECK(env, mc_session_send_chat(env->bots[0].session, "/say via command", error, sizeof(error)),
        "mc_session_send_chat accepted a command");
    CHECK(env, WAIT(env, find_chat(state_of(env, 1), "via command", &line), 10000),
        "the other bot received the say output");
    if (find_chat(state_of(env, 1), "via command", &line)) {
        printf("    text: %s (type %s)\n", line.text, line.chat_type);
        CHECK(env, strstr(line.text, "StateBot") != NULL, "it names the sender");
    }
    log_sync(env);
    CHECK(env, env->log != NULL && strstr(env->log, "[StateBot] via command") != NULL, "the console log shows the say");
    CHECK(env, !env->bots[0].disconnected, "the bot was not kicked");
    /* tab completion: the reply of command_suggestions */
    int32_t id = -1;
    McError mc_error = {0};
    CHECK(env, mc_client_state_request_suggestions(state_of(env, 0), "/gamemode ", &id, &mc_error),
        "request_suggestions sent tab_complete");
    McSuggestionsInfo info;
    CHECK(env, WAIT(env, mc_client_state_suggestions(state_of(env, 0), &info), 10000), "command_suggestions arrived");
    if (mc_client_state_suggestions(state_of(env, 0), &info)) {
        bool survival = false, spectator = false;
        for (size_t i = 0U; i < info.count; i++) {
            const char *entry = mc_client_state_suggestion_at(state_of(env, 0), i);
            if (strcmp(entry, "survival") == 0) survival = true;
            if (strcmp(entry, "spectator") == 0) spectator = true;
        }
        CHECK(env, survival && spectator && info.count == 4U, "the four game modes are suggested");
    }
}

static void scenario_tab(Env *env)
{
    McPlayerEntry a, b;
    CHECK(env, WAIT(env, has_player(state_of(env, 0), "StateBot2", &b), 10000), "bot 1 sees bot 2 on the list");
    CHECK(env, has_player(state_of(env, 0), "StateBot", &a), "bot 1 sees itself on the list");
    CHECK(env, WAIT(env, has_player(state_of(env, 1), "StateBot", &a), 10000), "bot 2 sees bot 1 on the list");
    McUuid rows[80];
    const size_t count = mc_client_state_tab_list(state_of(env, 0), rows, 80U);
    CHECK(env, count == 2U, "the tab list has two rows");
    char name[128];
    bool names = false;
    if (count == 2U && has_player(state_of(env, 0), "StateBot2", &b)) {
        names = mc_client_state_tab_name(state_of(env, 0), &b.id, name, sizeof(name)) && strcmp(name, "StateBot2") == 0;
    }
    CHECK(env, names, "the tab name of bot 2 is its name");
    CHECK(env, commandf(env, "gamemode creative StateBot2"), "gamemode command");
    CHECK(env, WAIT(env, has_player(state_of(env, 0), "StateBot2", &b) && b.game_mode == 1, 10000),
        "bot 1 sees bot 2 in creative");
}

static bool objective_named(const McClientState *state, const char *name, McObjectiveInfo *info)
{
    const size_t count = mc_client_state_objective_count(state);
    for (size_t i = 0U; i < count; i++) {
        if (mc_client_state_objective_at(state, i, info) && strcmp(info->name, name) == 0) return true;
    }
    return false;
}

static void scenario_scoreboard(Env *env)
{
    McObjectiveInfo objective;
    McScoreInfo score;
    CHECK(env, commandf(env, "scoreboard objectives add kills dummy {\"text\":\"Kills\"}"), "objectives add");
    CHECK(env, commandf(env, "scoreboard objectives setdisplay sidebar kills"), "objectives setdisplay");
    CHECK(env, commandf(env, "scoreboard players set StateBot kills 7"), "players set");
    CHECK(env, WAIT(env, objective_named(state_of(env, 0), "kills", &objective), 10000), "the objective arrived");
    if (objective_named(state_of(env, 0), "kills", &objective)) {
        CHECK(env, strcmp(objective.display_name, "Kills") == 0, "display name Kills");
        CHECK(env, objective.render_type == 0, "render type integer");
    }
    const char *slot = NULL;
    CHECK(env, WAIT(env, (slot = mc_client_state_display_slot(state_of(env, 0), 1)) != NULL, 10000), "the sidebar slot is set");
    CHECK(env, slot != NULL && strcmp(slot, "kills") == 0, "the sidebar shows kills");
    CHECK(env, WAIT(env, mc_client_state_score(state_of(env, 0), "StateBot", "kills", &score), 10000), "the score arrived");
    CHECK(env, mc_client_state_score(state_of(env, 0), "StateBot", "kills", &score) && score.value == 7, "score 7");
    CHECK(env, commandf(env, "scoreboard players add StateBot kills 3"), "players add");
    CHECK(env, WAIT(env, mc_client_state_score(state_of(env, 0), "StateBot", "kills", &score) && score.value == 10, 10000), "score 10");
    CHECK(env, commandf(env, "scoreboard players reset StateBot kills"), "players reset");
    CHECK(env, WAIT(env, !mc_client_state_score(state_of(env, 0), "StateBot", "kills", &score), 10000), "the score was reset");
    CHECK(env, commandf(env, "scoreboard objectives remove kills"), "objectives remove");
    CHECK(env, WAIT(env, !objective_named(state_of(env, 0), "kills", &objective), 10000), "the objective was removed");
    CHECK(env, mc_client_state_display_slot(state_of(env, 0), 1) == NULL, "the sidebar slot was cleared");
}

static void scenario_teams(Env *env)
{
    McTeamInfo team;
    McPlayerEntry b;
    char name[128];
    CHECK(env, commandf(env, "team add reds"), "team add");
    CHECK(env, commandf(env, "team modify reds prefix {\"text\":\"[R] \"}"), "team modify prefix");
    CHECK(env, commandf(env, "team modify reds color red"), "team modify color");
    CHECK(env, commandf(env, "team join reds StateBot2"), "team join");
    CHECK(env, WAIT(env, mc_client_state_team_count(state_of(env, 0)) == 1U
        && mc_client_state_team_at(state_of(env, 0), 0U, &team) && team.member_count == 1U, 10000), "the team arrived");
    if (mc_client_state_team_at(state_of(env, 0), 0U, &team)) {
        CHECK(env, strcmp(team.name, "reds") == 0, "team name reds");
        CHECK(env, strcmp(team.prefix, "[R] ") == 0, "prefix [R] ");
        CHECK(env, team.color == 12, "color red (12)");
    }
    const char *member = mc_client_state_team_member(state_of(env, 0), 0U, 0U);
    CHECK(env, member != NULL && strcmp(member, "StateBot2") == 0, "member StateBot2");
    const char *of = mc_client_state_team_of(state_of(env, 0), "StateBot2");
    CHECK(env, of != NULL && strcmp(of, "reds") == 0, "team_of StateBot2");
    bool tab = false;
    if (has_player(state_of(env, 0), "StateBot2", &b)) {
        tab = mc_client_state_tab_name(state_of(env, 0), &b.id, name, sizeof(name)) && strcmp(name, "[R] StateBot2") == 0;
    }
    CHECK(env, tab, "the tab name carries the prefix");
    CHECK(env, commandf(env, "team remove reds"), "team remove");
    CHECK(env, WAIT(env, mc_client_state_team_count(state_of(env, 0)) == 0U, 10000), "the team was removed");
}

static void scenario_bossbar(Env *env)
{
    McBossBar bar;
    CHECK(env, commandf(env, "bossbar add test:boss {\"text\":\"Big Boss\"}"), "bossbar add");
    CHECK(env, commandf(env, "bossbar set test:boss players @a"), "bossbar players");
    CHECK(env, commandf(env, "bossbar set test:boss max 100"), "bossbar max");
    CHECK(env, commandf(env, "bossbar set test:boss value 25"), "bossbar value");
    CHECK(env, commandf(env, "bossbar set test:boss color red"), "bossbar color");
    CHECK(env, commandf(env, "bossbar set test:boss style notched_6"), "bossbar style");
    CHECK(env, WAIT(env, mc_client_state_boss_bar_count(state_of(env, 0)) == 1U
        && mc_client_state_boss_bar_at(state_of(env, 0), 0U, &bar) && bar.color == 2 && bar.overlay == 1, 10000),
        "the boss bar arrived with colour and style");
    if (mc_client_state_boss_bar_at(state_of(env, 0), 0U, &bar)) {
        CHECK(env, strcmp(bar.name, "Big Boss") == 0, "name Big Boss");
        CHECK(env, fabsf(bar.progress - 0.25F) < 1e-6F, "progress 0.25");
    }
    for (int i = 0; i < 5; i++) pump(env);
    CHECK(env, fabsf(mc_client_state_boss_bar_progress(state_of(env, 0), 0U) - 0.25F) < 1e-3F, "the lerp settled on 0.25");
    CHECK(env, commandf(env, "bossbar set test:boss value 100"), "bossbar value 100");
    CHECK(env, WAIT(env, mc_client_state_boss_bar_at(state_of(env, 0), 0U, &bar) && bar.progress == 1.0F, 10000), "progress 1.0");
    CHECK(env, commandf(env, "bossbar remove test:boss"), "bossbar remove");
    CHECK(env, WAIT(env, mc_client_state_boss_bar_count(state_of(env, 0)) == 0U, 10000), "the boss bar was removed");
}

static void scenario_title(Env *env)
{
    McTitleState title;
    const char *text = NULL;
    int32_t left = 0;
    CHECK(env, commandf(env, "title StateBot times 5 200 5"), "title times");
    CHECK(env, commandf(env, "title StateBot subtitle {\"text\":\"Sub line\"}"), "title subtitle");
    CHECK(env, commandf(env, "title StateBot title {\"text\":\"Main title\"}"), "title title");
    CHECK(env, commandf(env, "title StateBot actionbar {\"text\":\"Action text\"}"), "title actionbar");
    CHECK(env, WAIT(env, (mc_client_state_title(state_of(env, 0), &title), title.title != NULL), 10000), "the title arrived");
    mc_client_state_title(state_of(env, 0), &title);
    CHECK(env, title.title != NULL && strcmp(title.title, "Main title") == 0, "title text");
    CHECK(env, title.subtitle != NULL && strcmp(title.subtitle, "Sub line") == 0, "subtitle text");
    CHECK(env, title.fade_in == 5 && title.stay == 200 && title.fade_out == 5, "timings 5 / 200 / 5");
    CHECK(env, WAIT(env, mc_client_state_overlay(state_of(env, 0), &text, &left) && strcmp(text, "Action text") == 0, 5000), "action bar text");
    CHECK(env, commandf(env, "title StateBot clear"), "title clear");
    CHECK(env, WAIT(env, (mc_client_state_title(state_of(env, 0), &title), title.title == NULL), 10000), "the title was cleared");
}

static void scenario_advancement(Env *env)
{
    McAdvancementInfo info;
    /* the server sends an advancement only once it is visible: the root after it is granted */
    CHECK(env, commandf(env, "advancement grant StateBot only minecraft:story/root"), "advancement grant");
    CHECK(env, WAIT(env, mc_client_state_advancement(state_of(env, 0), "minecraft:story/root", &info) && info.done, 15000),
        "story/root arrived and is done after the grant");
    CHECK(env, mc_client_state_advancement_count(state_of(env, 0)) >= 2U, "the root and a child are known");
    if (mc_client_state_advancement(state_of(env, 0), "minecraft:story/mine_stone", &info)) {
        CHECK(env, info.parent != NULL && strcmp(info.parent, "minecraft:story/root") == 0, "mine_stone has the story root as parent");
        CHECK(env, info.title != NULL && strcmp(info.title, "Stone Age") == 0, "title Stone Age");
        CHECK(env, !info.done, "not done yet");
    } else {
        CHECK(env, false, "story/mine_stone is in the tree");
    }
    CHECK(env, commandf(env, "advancement revoke StateBot only minecraft:story/root"), "advancement revoke");
    CHECK(env, WAIT(env, !mc_client_state_advancement(state_of(env, 0), "minecraft:story/root", &info) || !info.done, 15000),
        "story/root is gone or not done after the revoke");
    McError mc_error = {0};
    CHECK(env, mc_client_state_open_advancement_tab(state_of(env, 0), "minecraft:story/root", &mc_error), "open_advancement_tab sent");
    const char *tab = mc_client_state_selected_advancement_tab(state_of(env, 0));
    CHECK(env, tab != NULL && strcmp(tab, "minecraft:story/root") == 0, "the tab is selected locally");
    for (int i = 0; i < 10; i++) pump(env);
    CHECK(env, !env->bots[0].disconnected, "the server accepted seen_advancements");
}

static void scenario_stats(Env *env)
{
    McError mc_error = {0};
    for (int i = 0; i < 40; i++) pump(env);                 /* some play time */
    CHECK(env, mc_client_state_request_stats(state_of(env, 0), &mc_error), "request_stats sent");
    CHECK(env, WAIT(env, mc_client_state_stat_count(state_of(env, 0)) > 0U, 10000), "award_stats arrived");
    bool custom = false;
    for (size_t i = 0U; i < mc_client_state_stat_count(state_of(env, 0)); i++) {
        int32_t type = 0, value = 0, amount = 0;
        if (mc_client_state_stat_at(state_of(env, 0), i, &type, &value, &amount) && type == 8 && amount > 0) custom = true;
    }
    CHECK(env, custom, "a custom statistic (play time) has an amount");
}

static bool found_map(const McClientState *state, McMapData *map, int32_t *id)
{
    return mc_client_state_map_count(state) > 0U && mc_client_state_map_id_at(state, 0U, id)
        && mc_client_state_map(state, *id, map);
}

static void scenario_map(Env *env)
{
    int32_t id = -1;
    McMapData map;
    /* an empty map in the main hand; use_item turns it into a filled map */
    CHECK(env, commandf(env, "item replace entity StateBot weapon.mainhand with minecraft:map"), "empty map in the main hand");
    for (int i = 0; i < 10; i++) pump(env);
    McSession *session = env->bots[0].session;
    unsigned char packet[16];
    size_t size = 0U;
    packet[size++] = 0U;                                    /* hand: main */
    packet[size++] = 1U;                                    /* prediction sequence */
    memset(packet + size, 0, 8U);                           /* yaw 0, pitch 0 */
    size += 8U;
    char error[256] = {0};
    CHECK(env, mc_client_send(mc_session_client(session), SB_USE_ITEM, packet, size, error, sizeof(error)) == 0, "use_item sent");
    CHECK(env, WAIT(env, found_map(state_of(env, 0), &map, &id), 15000), "map_item_data arrived");
    if (found_map(state_of(env, 0), &map, &id)) {
        printf("    map id %d scale %d locked %d decorations %u\n", (int)id, (int)map.scale, map.locked ? 1 : 0,
            (unsigned)map.decoration_count);
        CHECK(env, map.scale == 0, "scale 0 (a fresh map)");
        CHECK(env, !map.locked, "not locked");
        size_t painted = 0U;
        for (size_t i = 0U; i < 16384U; i++) if (map.colors[i] != 0U) painted++;
        CHECK(env, painted > 0U, "the map has colours");
    }
}

static void scenario_leave(Env *env)
{
    McPlayerEntry b;
    mc_session_destroy(env->bots[1].session);
    env->bots[1].session = NULL;
    CHECK(env, WAIT(env, !has_player(state_of(env, 0), "StateBot2", &b), 15000), "bot 1 saw bot 2 leave");
    CHECK(env, mc_client_state_player_count(state_of(env, 0)) == 1U, "one player left on the list");
}

typedef struct {
    const char *name;
    void (*run)(Env *);
} Scenario;

static const Scenario SCENARIOS[] = {
    {"chat", scenario_chat},
    {"command", scenario_command},
    {"tab", scenario_tab},
    {"scoreboard", scenario_scoreboard},
    {"teams", scenario_teams},
    {"bossbar", scenario_bossbar},
    {"title", scenario_title},
    {"advancement", scenario_advancement},
    {"stats", scenario_stats},
    {"leave", scenario_leave},
    {"map", scenario_map},
};

static void check_log(Env *env)
{
    log_sync(env);
    static const char *const BAD[] = {"moved wrongly", "moved too quickly", "Exception", "Disconnecting",
        "was kicked", "Failed to"};
    for (size_t i = 0U; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        const bool found = env->log != NULL && strstr(env->log, BAD[i]) != NULL;
        char what[96];
        snprintf(what, sizeof(what), "the server log has no \"%s\"", BAD[i]);
        CHECK(env, !found, what);
        if (found) fprintf(stderr, "    log: %.200s\n", strstr(env->log, BAD[i]));
    }
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    long port = 25572;
    const char *server_dir = "tools/live/.work/state-live";
    const char *only = NULL;
    bool list = false;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) host = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = strtol(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--server-dir") == 0 && i + 1 < argc) server_dir = argv[++i];
        else if (strcmp(argv[i], "--only") == 0 && i + 1 < argc) only = argv[++i];
        else if (strcmp(argv[i], "--list") == 0) list = true;
        else die("unknown argument %s", argv[i]);
    }
    if (list) {
        for (size_t i = 0U; i < sizeof(SCENARIOS) / sizeof(SCENARIOS[0]); i++) puts(SCENARIOS[i].name);
        return 0;
    }
    Env env;
    memset(&env, 0, sizeof(env));
    env.host = host;
    env.port = (uint16_t)port;
    env.bots[0].user = "StateBot";
    env.bots[1].user = "StateBot2";
    snprintf(env.fifo, sizeof(env.fifo), "%s/console.fifo", server_dir);
    snprintf(env.log_path, sizeof(env.log_path), "%s/console.log", server_dir);
    struct stat info;
    if (stat(env.log_path, &info) != 0) die("no server log at %s", env.log_path);
    env.log_pos = (long)info.st_size;
    char error[512] = {0};
    printf("state_live: two bots on %s:%ld\n", host, port);
    if (!connect_bot(&env, &env.bots[0], error, sizeof(error))) die("connect StateBot: %s", error);
    if (!connect_bot(&env, &env.bots[1], error, sizeof(error))) die("connect StateBot2: %s", error);
    for (size_t i = 0U; i < sizeof(SCENARIOS) / sizeof(SCENARIOS[0]); i++) {
        if (only != NULL && strstr(only, SCENARIOS[i].name) == NULL) continue;
        printf("[%s]\n", SCENARIOS[i].name);
        const int before = env.failed;
        SCENARIOS[i].run(&env);
        printf("    %s\n", env.failed == before ? "PASS" : "FAILED");
    }
    if (only == NULL) check_log(&env);
    printf("state_live: %d checks passed, %d failed\n", env.passed, env.failed);
    for (int i = 0; i < 2; i++) if (env.bots[i].session != NULL) mc_session_destroy(env.bots[i].session);
    free(env.log);
    return env.failed == 0 ? 0 : 1;
}
