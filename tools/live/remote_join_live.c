/* remote_join_live: live check of a full session join against a remote
 * vanilla-compatible server, with the same polling pattern as the HIGH
 * renderer (mc_session_poll with a 0 ms timeout, one tick every 50 ms).
 *
 * Remote joins exercise frames split across TCP segments. mc_client_poll must
 * never abandon an in-flight frame because the poll interval elapsed; the
 * frame read is bounded by the client's own read timeout, not by the caller's
 * poll timeout. Before that was fixed, every join of a remote server died
 * with "Timeout durante la ricezione del frame" on the first split packet.
 *
 *     remote_join_live [--host H] [--port P] [--user NAME] [--seconds N]
 *                      [--poll-ms N] [--dump-id N] [--send TEXT]...
 *
 * The program exits 0 when the session reached PLAY and stayed connected for
 * --seconds without an error, 1 otherwise. --send TEXT repeats what the HIGH
 * renderer does with --send: the text is sent once in the world (a command
 * when it starts with "/"), e.g. --send "/list". --dump-id N logs
 * up to 2048 bytes of each clientbound play packet with that id, to read
 * the wire layout of a packet the state layer rejects.
 */

#define _POSIX_C_SOURCE 200809L

#include "api.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TICK_MS 50

typedef struct {
    long packets;
    McState last_state;
    int dump_id;              /* -1: no packet payload dump */
} Probe;

static double now_seconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void log_event(const char *fmt, ...)
{
    struct timespec ts;
    char stamp[32];
    va_list ap;

    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm;
    localtime_r(&ts.tv_sec, &tm);
    strftime(stamp, sizeof(stamp), "%H:%M:%S", &tm);
    fprintf(stderr, "[%s.%03ld] ", stamp, ts.tv_nsec / 1000000L);
    va_start(ap, fmt);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
    vfprintf(stderr, fmt, ap);
#pragma GCC diagnostic pop
    va_end(ap);
    fputc('\n', stderr);
}

/* The session callback: count the packets, announce the interesting ones and
 * the state transitions, exactly like the renderer observes them. */
static void on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size)
{
    Probe *p = userdata;
    const char *name;

    p->packets++;
    if (state != p->last_state) {
        log_event("state -> %d", (int)state);
        p->last_state = state;
    }
    if (state != MC_STATE_PLAY) return;
    if (id == p->dump_id) {
        static const char hex[] = "0123456789abcdef";
        size_t cap = size < 2048U ? size : 2048U;
        char dump[4097];
        for (size_t j = 0; j < cap; j++) {
            dump[j*2] = hex[payload[j] >> 4U];
            dump[j*2+1U] = hex[payload[j] & 15U];
        }
        dump[cap*2U] = '\0';
        log_event("packet %d (%zu bytes): %s", (int)id, size, dump);
    }
    name = mc_packet_name(777, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id);
    if (name != NULL && (strstr(name, "chat") != NULL || strstr(name, "system") != NULL
            || strstr(name, "disconnect") != NULL || strstr(name, "kick") != NULL
            || strstr(name, "title") != NULL || strstr(name, "respawn") != NULL)) {
        log_event("play packet %d (%s), %zu bytes", (int)id, name, size);
    }
}

int main(int argc, char **argv)
{
    const char *host = "localhost";
    const char *user = "JoinTest";
    uint16_t port = 25565;
    const char *send[8];
    int nsend = 0;
    unsigned int poll_ms = 0;          /* the HIGH pumpGame pattern */
    double seconds = 30.0;
    int dump_id = -1;
    int i;
    char error[512] = {0};
    McSession *session;
    McClientInformation info;
    McCallbacks callbacks;
    Probe probe;
    McPlayerInput input;
    double start, last_tick;
    int sent_done[8] = {0};
    long ticks = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) host = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) port = (uint16_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--user") == 0 && i + 1 < argc) user = argv[++i];
        else if (strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) seconds = atof(argv[++i]);
        else if (strcmp(argv[i], "--poll-ms") == 0 && i + 1 < argc) poll_ms = (unsigned int)atoi(argv[++i]);
        else if (strcmp(argv[i], "--dump-id") == 0 && i + 1 < argc) dump_id = atoi(argv[++i]);
        else if (strcmp(argv[i], "--send") == 0 && i + 1 < argc && nsend < 8) send[nsend++] = argv[++i];
        else {
            fprintf(stderr, "uso: %s [--host H] [--port P] [--user NAME] [--seconds N] [--poll-ms N] [--dump-id N] [--send TEXT]...\n", argv[0]);
            return 2;
        }
    }

    memset(&probe, 0, sizeof(probe));
    probe.dump_id = dump_id;

    session = mc_session_create(error, sizeof(error));
    if (session == NULL) {
        log_event("create: %s", error);
        return 1;
    }
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = on_packet;
    mc_session_set_callbacks(session, &callbacks, &probe);

    log_event("connecting to %s:%u as %s (poll %u ms, %g s)", host, port, user, poll_ms, seconds);
    if (mc_session_connect(session, host, port, user, error, sizeof(error)) != 0) {
        log_event("cannot connect to %s:%u as %s: %s", host, port, user, error);
        mc_session_destroy(session);
        return 1;
    }
    memset(&info, 0, sizeof(info));
    info.locale = "en_us";
    info.view_distance = 8;
    info.chat_colors = true;
    info.skin_parts = 0x7FU;
    info.show_cape = true;
    info.main_hand = 1;
    info.server_listing = true;
    if (mc_client_send_client_information(mc_session_client(session), &info,
            error, sizeof(error)) != 0) {
        log_event("client information: %s", error);
        mc_session_destroy(session);
        return 1;
    }

    start = now_seconds();
    last_tick = start;
    while (now_seconds() - start < seconds) {
        int r;

        /* the renderer pattern: drain every packet that is ready, non-blocking */
        while ((r = mc_session_poll(session, poll_ms, error, sizeof(error))) == 1) {}
        if (r < 0) {
            log_event("FAILED after %ld packets and %ld ticks: %s",
                probe.packets, ticks, error);
            mc_session_destroy(session);
            return 1;
        }
        if (mc_client_state(mc_session_client(session)) == MC_STATE_PLAY) {
            double t = now_seconds();
            if (t - last_tick >= 0.05) {
                last_tick = t;
                memset(&input, 0, sizeof(input));
                if (mc_session_tick(session, &input, error, sizeof(error)) != 0) {
                    log_event("tick: %s", error);
                    mc_session_destroy(session);
                    return 1;
                }
                ticks++;
                /* --send: once in the world, spaced like the renderer does */
                for (i = 0; i < nsend; i++) {
                    if (!sent_done[i] && ticks > 30 + 10 * i) {
                        if (!mc_session_send_chat(session, send[i], error, sizeof(error))) {
                            log_event("send %d failed: %s", i + 1, error);
                            mc_session_destroy(session);
                            return 1;
                        }
                        sent_done[i] = 1;
                        log_event("sent message %d", i + 1);
                    }
                }
            }
        }
        if (!poll_ms) {
            const struct timespec idle = {.tv_nsec = 1000000L};
            nanosleep(&idle, NULL);
        }
    }

    if (mc_client_state(mc_session_client(session)) != MC_STATE_PLAY) {
        log_event("FAILED: not in PLAY after %g s (state %d, %ld packets)",
            seconds, (int)mc_client_state(mc_session_client(session)), probe.packets);
        mc_session_destroy(session);
        return 1;
    }
    for (i = 0; i < nsend; i++) {
        if (!sent_done[i]) {
            log_event("FAILED: message %d was never sent", i + 1);
            mc_session_destroy(session);
            return 1;
        }
    }
    log_event("OK: joined %s:%u as %s, %ld packets, %ld ticks, %g s, %d messages sent",
        host, port, user, probe.packets, ticks, seconds, nsend);
    mc_session_destroy(session);
    return 0;
}
