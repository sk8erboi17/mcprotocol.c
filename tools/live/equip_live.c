/* equip_live: live check that a player holding items with data components
 * does not disconnect the players who see it.
 *
 * Two bots built on McSession (protocol 777) join the local vanilla 26.3
 * server run by tools/live/local_server.py. The holder is given a filled map
 * (`give`, then a filled map with a map_id in the main hand), a damaged named
 * sword and an enchanted helmet through the console; the server sends the
 * observer a set_equipment packet for each. Before the component decoder was
 * fixed such a packet failed to decode and the session dropped the observer.
 * The check: the observer is still connected after all of them, still tracks
 * the holder as an entity, and the server log has no kick or exception line.
 *
 *     equip_live [--host H] [--port P] [--server-dir DIR]
 *
 * `make live-equip` starts a fresh server on port 25576, runs this program and
 * stops the server. */

#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <errno.h>
#include <fcntl.h>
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
#define CB_SET_EQUIPMENT 104

typedef struct {
    McSession *session;
    const char *user;
    bool spawned, disconnected;
    unsigned positions;
    unsigned equipment_packets;
    char reason[256];
} Bot;

static const char *g_fifo;

__attribute__((format(printf, 1, 2))) static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("equip_live: ", stderr);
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

static bool console_write(const char *command)
{
    const int fd = open(g_fifo, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return false;
    char line[1024];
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

static void on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size)
{
    Bot *bot = userdata;
    if (state != MC_STATE_PLAY) return;
    if (id == CB_LOGIN) {
        bot->spawned = true;
    } else if (id == CB_PLAYER_POSITION) {
        bot->positions++;
    } else if (id == CB_SET_EQUIPMENT) {
        bot->equipment_packets++;
    } else if (id == CB_DISCONNECT) {
        bot->disconnected = true;
        const size_t length = size < sizeof(bot->reason) - 1U ? size : sizeof(bot->reason) - 1U;
        for (size_t i = 0; i < length; i++) {
            bot->reason[i] = payload[i] >= 32U && payload[i] < 127U ? (char)payload[i] : '.';
        }
        bot->reason[length] = '\0';
    }
}

/* one game tick of one bot: drain packets for TICK_MS, then tick */
static void bot_tick(Bot *bot)
{
    if (bot->disconnected) return;
    char error[512] = {0};
    const int polled = mc_session_poll(bot->session, 0U, error, sizeof(error));
    if (polled < 0) {
        bot->disconnected = true;
        snprintf(bot->reason, sizeof(bot->reason), "poll: %s", error);
        return;
    }
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    if (mc_session_tick(bot->session, &input, error, sizeof(error)) != 0) {
        bot->disconnected = true;
        snprintf(bot->reason, sizeof(bot->reason), "tick: %s", error);
    }
}

static void pump(Bot **bots, size_t count, int ticks)
{
    for (int t = 0; t < ticks; t++) {
        const int64_t end = now_ms() + TICK_MS;
        for (size_t i = 0; i < count; i++) {
            /* several polls per tick so queued packets are consumed */
            for (int p = 0; p < 4; p++) bot_tick(bots[i]);
        }
        while (now_ms() < end) usleep(2000);
    }
}

static void join(Bot *bot, const char *host, uint16_t port, const char *user, Bot **all, size_t count)
{
    char error[512] = {0};
    bot->user = user;
    bot->session = mc_session_create(error, sizeof(error));
    if (bot->session == NULL) die("session: %s", error);
    McCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = on_packet;
    mc_session_set_callbacks(bot->session, &callbacks, bot);
    if (mc_session_connect(bot->session, host, port, user, error, sizeof(error)) != 0) {
        die("connect %s: %s", user, error);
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
            sizeof(error)) != 0) {
        die("client information: %s", error);
    }
    const int64_t deadline = now_ms() + 60000;
    while (!(bot->spawned && bot->positions > 0U)) {
        if (now_ms() > deadline) die("%s: no spawn within 60 s", user);
        pump(all, count, 1);
        if (bot->disconnected) die("%s disconnected while joining: %s", user, bot->reason);
    }
}

static int failed;

static void check(bool ok, const char *what)
{
    printf("    %s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failed++;
}

static bool log_has(const char *path, const char *needle, long from)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;
    if (fseek(file, from, SEEK_SET) != 0) {
        fclose(file);
        return false;
    }
    char line[4096];
    bool found = false;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strstr(line, needle) != NULL) found = true;
    }
    fclose(file);
    return found;
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    long port = 25576;
    const char *server_dir = "tools/live/.work/equip-live";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) host = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = strtol(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--server-dir") == 0 && i + 1 < argc) server_dir = argv[++i];
        else die("unknown argument %s", argv[i]);
    }
    if (port == 25565 || port == 25575) die("refusing port %ld", port);
    char fifo[1024];
    char log_path[1024];
    snprintf(fifo, sizeof(fifo), "%s/console.fifo", server_dir);
    snprintf(log_path, sizeof(log_path), "%s/console.log", server_dir);
    g_fifo = fifo;
    struct stat info;
    if (stat(log_path, &info) != 0) die("no server log at %s", log_path);
    const long log_start = (long)info.st_size;

    Bot observer, holder;
    memset(&observer, 0, sizeof(observer));
    memset(&holder, 0, sizeof(holder));
    Bot *both[2] = {&observer, &holder};
    printf("equip_live: Observer and Holder on %s:%ld\n", host, port);
    join(&observer, host, (uint16_t)port, "EquipObserver", both, 1);
    join(&holder, host, (uint16_t)port, "EquipHolder", both, 2);
    pump(both, 2, 40);
    check(!observer.disconnected && !holder.disconnected, "both bots joined");
    check(mc_world_entity_count(mc_session_world(observer.session)) >= 1U,
        "the observer tracks the holder");

    static const char *const commands[] = {
        "give EquipHolder minecraft:filled_map",
        "item replace entity EquipHolder weapon.mainhand with minecraft:filled_map[map_id=7]",
        "item replace entity EquipHolder weapon.offhand with minecraft:diamond_sword[damage=12,custom_name='\"Blade\"']",
        "item replace entity EquipHolder armor.head with minecraft:iron_helmet[enchantments={'minecraft:protection':3},damage=3]",
        "item replace entity EquipHolder armor.chest with minecraft:leather_chestplate[dyed_color=16711680]",
        "item replace entity EquipHolder weapon.mainhand with minecraft:filled_map[map_id=9,map_post_processing=lock]",
    };
    const unsigned before = observer.equipment_packets;
    for (size_t i = 0; i < sizeof(commands) / sizeof(commands[0]); i++) {
        if (!console_write(commands[i])) die("console write failed");
        pump(both, 2, 20);
    }
    pump(both, 2, 40);
    check(observer.equipment_packets - before >= 4U, "the observer received the equipment packets");
    check(!observer.disconnected, observer.disconnected ? observer.reason : "the observer is still connected");
    check(!holder.disconnected, "the holder is still connected");
    check(mc_world_entity_count(mc_session_world(observer.session)) >= 1U,
        "the observer still tracks the holder");
    check(!log_has(log_path, "lost connection", log_start) || !log_has(log_path, "Disconnecting EquipObserver", log_start),
        "the server did not drop the observer");
    check(!log_has(log_path, "Exception", log_start), "no exception in the server log");
    printf("equip_live: %d failed\n", failed);
    mc_session_destroy(observer.session);
    mc_session_destroy(holder.session);
    return failed == 0 ? 0 : 1;
}
