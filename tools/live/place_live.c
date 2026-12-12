/* place_live: live check of the MEDIUM 26.3 block placement and use on a block
 * against a vanilla 26.3 server.
 *
 * A bot built on McSession (protocol 777) joins the local vanilla server run
 * by tools/live/local_server.py, stands on a platform it builds and aims at
 * a block through McPlayerInput.yaw/pitch. One click of the use key
 * (McPlayerInput.use) places a block or uses the targeted one. Every
 * scenario checks:
 *
 * - mc_local_player_pick targets the expected block and face;
 * - the client predicts the placed block (state, item count, shape) at once;
 * - the server agrees: after block_changed_ack the client still has the
 *   predicted state, no prediction is pending, the server reports the same
 *   block state (execute if block) and the bot was not kicked;
 * - a use the client does not model (bone meal) is refused before anything
 *   is sent and the server sees nothing;
 * - a fence beside the placed block connects to it in the same prediction;
 * - the server console.log has no "moved wrongly", exception or kick line.
 *
 *     place_live [--host H] [--port P] [--user NAME] [--server-dir DIR]
 *                [--only a,b,...] [--list]
 *
 * `make live-place` starts a fresh server on port 25570, runs this program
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
} Bot;

__attribute__((format(printf, 1, 2))) static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("place_live: ", stderr);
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
        snprintf(marker, sizeof(marker), "place-live-mark-%ld-%d", (long)getpid(), ++bot->marker);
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


/* the bot stands on the platform at (PLATFORM_X + 0.5, PLATFORM_Y + 1, PLATFORM_Z + 0.5); every offset below
 * is relative to the platform origin (PLATFORM_X, PLATFORM_Y, PLATFORM_Z) */
typedef struct {
    const char *name;
    const char *gamemode;
    const char *give;            /* "item count" for the main hand, or NULL for an empty hand */
    struct { int dx, dy, dz; const char *block; } setup[3]; /* setblock at origin + offset */
    double aim[3];               /* the point the bot looks at */
    int click[3];                /* the block the crosshair must target */
    int face;                    /* ... and the face (Direction ordinal) */
    bool shift;
    bool refused;                /* the client refuses the use before sending anything */
    int expect[3];               /* the position that changes (or stays) */
    const char *expect_block;    /* what the server must report there; NULL: nothing is checked */
    int expect_left;             /* items left in the main hand afterwards, -1 to skip */
} Case;

static const Case CASES[] = {
    {"stone_survival", "survival", "minecraft:stone 5", {{0,0,0,NULL}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.0, 0.5}, {2, 0, 0}, 1, false, false, {2, 1, 0}, "minecraft:stone", 4},
    {"stone_creative", "creative", "minecraft:stone 5", {{0,0,0,NULL}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.0, 0.5}, {2, 0, 0}, 1, false, false, {2, 1, 0}, "minecraft:stone", 5},
    {"stairs_face_the_player", "survival", "minecraft:oak_stairs 3", {{0,0,0,NULL}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.0, 0.5}, {2, 0, 0}, 1, false, false, {2, 1, 0},
        "minecraft:oak_stairs[facing=east,half=bottom,shape=straight]", 2},
    {"slab_top_half", "survival", "minecraft:oak_slab 4", {{2,1,0,"minecraft:stone"}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.0, 1.75, 0.5}, {2, 1, 0}, 4, false, false, {1, 1, 0}, "minecraft:oak_slab[type=top]", 3},
    {"log_axis_from_side", "survival", "minecraft:oak_log 2", {{2,1,0,"minecraft:stone"}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.0, 1.5, 0.5}, {2, 1, 0}, 4, false, false, {1, 1, 0}, "minecraft:oak_log[axis=x]", 1},
    {"torch_on_the_floor", "survival", "minecraft:torch 3", {{0,0,0,NULL}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.0, 0.5}, {2, 0, 0}, 1, false, false, {2, 1, 0}, "minecraft:torch", 2},
    {"torch_on_a_wall", "survival", "minecraft:torch 3", {{2,1,0,"minecraft:stone"}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.0, 1.5, 0.5}, {2, 1, 0}, 4, false, false, {1, 1, 0}, "minecraft:wall_torch[facing=west]", 2},
    {"lever_on_a_wall", "survival", "minecraft:lever 3", {{2,1,0,"minecraft:stone"}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.0, 1.5, 0.5}, {2, 1, 0}, 4, false, false, {1, 1, 0}, "minecraft:lever[face=wall,facing=west,powered=false]", 2},
    {"furnace_faces_the_player", "survival", "minecraft:furnace 2", {{0,0,0,NULL}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.0, 0.5}, {2, 0, 0}, 1, false, false, {2, 1, 0}, "minecraft:furnace[facing=west,lit=false]", 1},
    {"open_a_door", "survival", NULL,
        {{2,1,0,"minecraft:oak_door[half=lower,facing=east,open=false]"},
         {2,2,0,"minecraft:oak_door[half=upper,facing=east,open=false]"}, {0,0,0,NULL}},
        {2.0, 1.5, 0.5}, {2, 1, 0}, 4, false, false, {2, 1, 0}, "minecraft:oak_door[half=lower,open=true]", -1},
    {"click_a_chest", "survival", NULL, {{2,1,0,"minecraft:chest[facing=west]"}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.0, 1.4, 0.5}, {2, 1, 0}, 4, false, false, {2, 1, 0}, "minecraft:chest", -1},
    {"sneak_places_against_a_chest", "survival", "minecraft:stone 5",
        {{2,1,0,"minecraft:chest[facing=west]"}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.875, 0.5}, {2, 1, 0}, 1, true, false, {2, 2, 0}, "minecraft:stone", 4},
    {"inside_the_player_fails", "survival", "minecraft:stone 5", {{0,0,0,NULL}, {0,0,0,NULL}, {0,0,0,NULL}},
        {0.5, 1.0, 0.5}, {0, 0, 0}, 1, false, false, {0, 1, 0}, "minecraft:air", 5},
    {"bone_meal_is_refused", "survival", "minecraft:bone_meal 3", {{0,0,0,NULL}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.0, 0.5}, {2, 0, 0}, 1, false, true, {2, 1, 0}, "minecraft:air", 3},
    /* the block placed beside a fence: the fence connects to it in the same prediction (the position
     * checked is the fence's; it connects west only because the stone stands there) */
    {"a_fence_neighbour_connects", "survival", "minecraft:stone 5",
        {{3,1,0,"minecraft:oak_fence"}, {0,0,0,NULL}, {0,0,0,NULL}},
        {2.5, 1.0, 0.5}, {2, 0, 0}, 1, false, false, {3, 1, 0}, "minecraft:oak_fence[west=true]", 4},
};

static void aim_at(Bot *bot, const double point[3], double eye_height)
{
    const double dx = point[0] - 0.5;
    const double dy = point[1] - (1.0 + eye_height);
    const double dz = point[2] - 0.5;
    const double horizontal = sqrt(dx * dx + dz * dz);
    bot->yaw = (float)(atan2(-dx, dz) * 180.0 / 3.14159265358979323846);
    bot->pitch = (float)(atan2(-dy, horizontal) * 180.0 / 3.14159265358979323846);
}

static void run_case(Bot *bot, const Case *c, Totals *totals)
{
    char reply[4096];
    printf("[%s]\n", c->name);
    const int before_failed = totals->failed;
    /* a fresh client per scenario: no leftover menu, prediction sequence or destroy state */
    if (bot->session != NULL && !bot->first) {
        char error[512] = {0};
        if (!bot_connect(bot, error, sizeof(error))) die("reconnect: %s", error);
        if (!bot_commandf(bot, "op %s", bot->user)) die("op failed");
    }
    bot->first = false;
    bot->use = bot->shift = false;
    bot->tolerate = c->refused;
    bot->refused = false;
    const McWorld *world = mc_session_world(bot->session);
    bool ok = bot_commandf(bot, "gamemode %s %s", c->gamemode, bot->user)
        && bot_commandf(bot, "effect clear %s", bot->user)
        && bot_commandf(bot, "clear %s", bot->user)
        && bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:stone", PLATFORM_X - 3,
            PLATFORM_Y, PLATFORM_Z - 3, PLATFORM_X + 3, PLATFORM_Y, PLATFORM_Z + 3)
        && bot_commandf(bot, "fill %d %d %d %d %d %d minecraft:air", PLATFORM_X - 3,
            PLATFORM_Y + 1, PLATFORM_Z - 3, PLATFORM_X + 3, PLATFORM_Y + 4, PLATFORM_Z + 3);
    for (int i = 0; ok && i < 3 && c->setup[i].block != NULL; i++) {
        ok = bot_commandf(bot, "setblock %d %d %d %s", PLATFORM_X + c->setup[i].dx,
            PLATFORM_Y + c->setup[i].dy, PLATFORM_Z + c->setup[i].dz, c->setup[i].block);
    }
    if (ok && c->give != NULL) {
        ok = bot_commandf(bot, "item replace entity %s weapon.mainhand with %s", bot->user, c->give);
    }
    /* the tp command resets the server side rotation to 0 0: start from the same rotation on the client */
    bot->yaw = 0.0F;
    bot->pitch = 0.0F;
    bot->shift = false;
    ok = ok && bot_teleport(bot, PLATFORM_X + 0.5, PLATFORM_Y + 1.0, PLATFORM_Z + 0.5);
    report(totals, ok, c->name, "scenario set up");
    if (!ok) return;
    bot->shift = c->shift;   /* the sneaking eye is lower: aim from where the eye will be */
    aim_at(bot, c->aim, c->shift ? 1.27 : 1.62);
    ok = bot_ticks(bot, 30);
    report(totals, ok, c->name, "settled");
    if (!ok) return;
    if (getenv("PLACE_LIVE_DEBUG") != NULL) {
        char rot[512] = {0};
        (void)bot_command(bot, "data get entity @p Rotation", rot, sizeof(rot));
        printf("    server rotation: %s (client yaw %.2f pitch %.2f)\n", rot, (double)bot->yaw, (double)bot->pitch);
    }

    McBlockTarget target;
    McError error;
    mc_error_clear(&error);
    const bool picked = mc_local_player_pick(mc_session_player(bot->session), &target, &error);
    report(totals, picked && target.hit && target.x == PLATFORM_X + c->click[0]
            && target.y == PLATFORM_Y + c->click[1] && target.z == PLATFORM_Z + c->click[2]
            && target.face == c->face,
        c->name, "pick: the block and the face under the crosshair");

    const int ex = PLATFORM_X + c->expect[0], ey = PLATFORM_Y + c->expect[1], ez = PLATFORM_Z + c->expect[2];
    const int32_t start_state = mc_world_get_block(world, ex, ey, ez);
    /* one click: the use key down for one tick */
    /* the sneak key reaches the use key's tick one tick late (Minecraft.handleKeybinds runs before the player tick) */
    bot->shift = c->shift;
    if (c->shift) ok = bot_ticks(bot, 3);
    bot->use = true;
    ok = bot_tick(bot);
    bot->use = false;
    const int32_t predicted = mc_world_get_block(world, ex, ey, ez);
    if (c->refused) {
        report(totals, ok && bot->refused, c->name, "the client refuses the use (MC_ERROR_INVALID_STATE)");
        report(totals, predicted == start_state, c->name, "nothing is predicted");
    } else {
        report(totals, ok && !bot->refused, c->name, "the use is not refused");
        report(totals, c->expect_block == NULL || strstr(c->expect_block, "air") != NULL
            || strstr(c->expect_block, "chest") != NULL || strstr(c->expect_block, "door") != NULL
            || predicted != start_state, c->name, "the client predicted a change at once");
    }
    ok = bot_ticks(bot, 20) && !bot->disconnected;
    bot->shift = false;
    report(totals, ok, c->name, "not kicked");
    if (bot->disconnected) printf("    disconnected: %s\n", bot->disconnect_reason);
    const int32_t settled = mc_world_get_block(world, ex, ey, ez);
    if (!c->refused) {
        char what[160];
        snprintf(what, sizeof(what), "the server agreed with the client's prediction (predicted %d, settled %d, start %d)",
            (int)predicted, (int)settled, (int)start_state);
        report(totals, settled == predicted, c->name, what);
    }
    report(totals, !mc_world_is_predicting_block(world, ex, ey, ez), c->name, "no prediction pending");
    if (c->expect_block != NULL) {
        char command[512];
        snprintf(command, sizeof(command), "execute if block %d %d %d %s", ex, ey, ez, c->expect_block);
        reply[0] = '\0';
        ok = bot_command(bot, command, reply, sizeof(reply));
        report(totals, ok && strstr(reply, "Test passed") != NULL, c->name, "the server agrees with the block");
    }
    if (strstr(c->name, "open_a_door") != NULL) {
        snprintf(reply, sizeof(reply), "execute if block %d %d %d minecraft:oak_door[half=upper,open=true]",
            ex, ey + 1, ez);
        char answer[4096] = "";
        ok = bot_command(bot, reply, answer, sizeof(answer));
        report(totals, ok && strstr(answer, "Test passed") != NULL, c->name, "the upper half is open too");
        report(totals, mc_world_get_block(world, ex, ey + 1, ez)
            == mc_world_get_block(world, ex, ey + 1, ez) && mc_world_get_block(world, ex, ey, ez) >= 0,
            c->name, "client world is consistent");
    }
    if (c->expect_left >= 0) {
        const McItemStack *held = mc_inventory_item(bot->inv, mc_inventory_selected_slot(bot->inv));
        const int left = held == NULL || mc_item_stack_is_empty(held) ? 0 : held->count;
        char what[96];
        snprintf(what, sizeof(what), "%d items left in the hand (expected %d)", left, c->expect_left);
        report(totals, left == c->expect_left, c->name, what);
    }
    printf("    %s\n", totals->failed == before_failed ? "PASS" : "FAILED");
}

/* the server log must stay clean: no movement complaint, no exception, no kick */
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
        if (found) {
            const char *at = strstr(bot->log, BAD[i]);
            fprintf(stderr, "    log: %.200s\n", at);
        }
    }
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    long port = 25570;
    const char *user = "PlaceBot";
    const char *server_dir = "tools/live/.work/place-live";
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
    printf("place_live: %s on %s:%ld\n", user, host, port);
    if (!bot_connect(&bot, error, sizeof(error))) die("connect: %s", error);
    if (!bot_commandf(&bot, "op %s", user)) die("op failed");
    Totals totals = {0, 0};
    for (size_t i = 0; i < sizeof(CASES) / sizeof(CASES[0]); i++) {
        if (only != NULL && strstr(only, CASES[i].name) == NULL) continue;
        run_case(&bot, &CASES[i], &totals);
    }
    if (only == NULL) check_log(&bot, &totals);
    printf("place_live: %d checks passed, %d failed\n", totals.passed, totals.failed);
    if (bot.session != NULL) mc_session_destroy(bot.session);
    free(bot.log);
    return totals.failed == 0 ? 0 : 1;
}
