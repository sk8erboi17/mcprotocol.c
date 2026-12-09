/* inventory_live: live check of the MEDIUM 26.3 inventory, containers,
 * offhand and light against a vanilla 26.3 server.
 *
 * A bot built on McSession (protocol 777) joins the local vanilla server run
 * by tools/live/local_server.py and replays every client recording of the
 * inventory catalog (tests/fixtures/inventory/client/<name>.trace, made on
 * the real 26.3 client by tools/physics_recorder) through the MEDIUM API,
 * one mc_session_tick every 50 ms:
 *
 * - setup: the trace's "# console:" commands (blocks, items, game mode,
 *   experience) at the recorded coordinates, the recorded start position,
 *   rotation and selected slot;
 * - containers open as they did for the real client: use_item_on on the
 *   placed block (chest, dispenser, furnace, anvil, ...) or interact on the
 *   villager or the mount (the recorded payload, usingSecondaryAction
 *   included, sent to the nearest entity), with the recorded hit and the
 *   bot's own prediction sequence;
 *   a menu no vanilla block opens (generic_9x2, _9x4, _9x5) was injected
 *   into the real client by the recorder ("#@ client inject"): the bot
 *   applies the same open_screen and container_set_content to its own
 *   inventory (mc_inventory_apply_packet) at the same point. The server
 *   never opened that menu and ignores its clicks (container id
 *   mismatch), so those scenarios check the bot's own predictions and
 *   sends against the real client's, and that the server corrects nothing;
 * - every recorded action runs through the MEDIUM API on the recorded tick:
 *   mc_inventory_click, _click_button, _close, _select_trade, _rename_item,
 *   _set_beacon, _set_slot_state, _select_hotbar, _swap_offhand, _drop,
 *   _use_item, _release_use_item, _pick_block, _pick_entity,
 *   _creative_set_slot.
 *
 * Checks per scenario (each one fails the scenario):
 * - no correction: every container_set_content, container_set_slot,
 *   set_cursor_item and set_player_inventory the server sends after the
 *   menu opened must be one the real client also received in the recording
 *   (same packet, same container role and slot): a server-side result such
 *   as a crafting output, the lectern book, a smelted item or the stack the
 *   server puts back on close. Anything else is the server correcting the
 *   client's prediction (wrong slot contents, a wrong HashedStack hash, a
 *   stale state id) and is listed;
 * - no kick, and every action returns what it returned in the recording;
 * - offhand: after the swap-offhand key the main hand and offhand items are
 *   swapped (once the server answered), and a SWAP click with button 40
 *   swaps the clicked slot with the offhand.
 *
 * Reported as well: whether each action sent the real client's packets
 * (container_click without container and state id, hash entries in type id
 * order; use_item and player_action without the sequence), whether the
 * state right after each action equals the real client's, and whether the
 * final state equals the recording's.
 *
 * Light: the bot places torches with use_item_on and breaks them with
 * player_action START_DESTROY_BLOCK (once also under a roof the server
 * builds and removes). After each change, mc_world_light over 31x31 columns
 * of the torch's chunk section is compared with the light data the server
 * sends: a second connection (a LOW McClient) is teleported next to the
 * torch and the sky and block light arrays of the level_chunk_with_light
 * packets it receives are read.
 *
 *     inventory_live [--host H] [--port P] [--user NAME] [--observer NAME]
 *                    [--server-dir DIR] [--trace-dir DIR] [--only a,b,...]
 *                    [--no-light] [--list] [--self-check]
 *
 * Defaults: 127.0.0.1, $MC_LOCAL_SERVER_PORT or 25568, PhysBot2 (the name
 * the recordings used) and PhysBot1 (both opped by local_server.py),
 * tools/live/.work/inventory-live, tests/fixtures/inventory/client (paths
 * relative to the repository root). `make live-inventory` starts a fresh
 * server there, runs this program and stops the server.
 *
 * --self-check tests the checker itself: every container_click goes out
 * with a wrong state id, so the server answers each one with a full resync
 * (ServerGamePacketListenerImpl.handleContainerClick broadcastFullState) and
 * every scenario that clicks must FAIL with corrections, except the
 * injected menus (the server ignores their clicks).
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
#define LIVE_POST_TICKS 20
#define LIVE_SETTLE_QUIET 10
#define LIVE_SETTLE_MIN 20
#define LIVE_SETTLE_MAX 400
#define LIVE_MAX_MENU_SLOTS 64
#define LIVE_MAX_WORDS 64
#define LIVE_LINE_SIZE 65536
#define LIVE_DETAIL_LIMIT 4
/* the light spots: x = LIGHT_ORIGIN_X + LIGHT_SPACING * case, z = 0 */
#define LIGHT_ORIGIN_X 40960
#define LIGHT_SPACING 512
#define LIGHT_RADIUS 15
#define LIGHT_MIN_Y (-64)
#define LIGHT_MAX_Y (-49)
#define LIGHT_PARK_Z (-4096)
/* overworld: 24 sections from y -64, light sections one below and above */
#define LIGHT_MIN_SECTION (-5)
#define LIGHT_SECTION_COUNT 26

/* Protocol 777 PLAY packet ids, checked against the LOW catalog at start. */
enum {
    CB_SPAWN_ENTITY = 1,
    CB_CONTAINER_CLOSE = 17,
    CB_CONTAINER_CONTENT = 18,
    CB_CONTAINER_SLOT = 20,
    CB_DISCONNECT = 32,
    CB_FORGET_CHUNK = 38,
    CB_CHUNK = 46,
    CB_LOGIN = 50,
    CB_OPEN_SCREEN = 60,
    CB_PLAYER_POSITION = 73,
    CB_REMOVE_ENTITIES = 78,
    CB_SET_CURSOR = 98,
    CB_SET_HELD_SLOT = 107,
    CB_SET_PLAYER_INVENTORY = 110,
    SB_CONTAINER_BUTTON = 17,
    SB_CONTAINER_CLICK = 18,
    SB_CONTAINER_CLOSE = 19,
    SB_SLOT_STATE = 20,
    SB_INTERACT = 26,
    SB_PLAYER_ACTION = 41,
    SB_USE_ITEM_ON = 66,
    SB_USE_ITEM = 67
};

static const struct {
    int32_t id;
    McPacketDirection direction;
    const char *name;
} PACKET_IDS[] = {
    {CB_SPAWN_ENTITY, MC_PACKET_CLIENTBOUND, "spawn_entity"},
    {CB_CONTAINER_CLOSE, MC_PACKET_CLIENTBOUND, "close_window"},
    {CB_CONTAINER_CONTENT, MC_PACKET_CLIENTBOUND, "window_items"},
    {CB_CONTAINER_SLOT, MC_PACKET_CLIENTBOUND, "set_slot"},
    {CB_DISCONNECT, MC_PACKET_CLIENTBOUND, "kick_disconnect"},
    {CB_FORGET_CHUNK, MC_PACKET_CLIENTBOUND, "unload_chunk"},
    {CB_CHUNK, MC_PACKET_CLIENTBOUND, "map_chunk"},
    {CB_LOGIN, MC_PACKET_CLIENTBOUND, "login"},
    {CB_OPEN_SCREEN, MC_PACKET_CLIENTBOUND, "open_window"},
    {CB_PLAYER_POSITION, MC_PACKET_CLIENTBOUND, "position"},
    {CB_REMOVE_ENTITIES, MC_PACKET_CLIENTBOUND, "entity_destroy"},
    {CB_SET_CURSOR, MC_PACKET_CLIENTBOUND, "set_cursor_item"},
    {CB_SET_HELD_SLOT, MC_PACKET_CLIENTBOUND, "held_item_slot"},
    {CB_SET_PLAYER_INVENTORY, MC_PACKET_CLIENTBOUND, "set_player_inventory"},
    {SB_CONTAINER_BUTTON, MC_PACKET_SERVERBOUND, "enchant_item"},
    {SB_CONTAINER_CLICK, MC_PACKET_SERVERBOUND, "window_click"},
    {SB_CONTAINER_CLOSE, MC_PACKET_SERVERBOUND, "close_window"},
    {SB_SLOT_STATE, MC_PACKET_SERVERBOUND, "set_slot_state"},
    {SB_INTERACT, MC_PACKET_SERVERBOUND, "use_entity"},
    {SB_PLAYER_ACTION, MC_PACKET_SERVERBOUND, "block_dig"},
    {SB_USE_ITEM_ON, MC_PACKET_SERVERBOUND, "block_place"},
    {SB_USE_ITEM, MC_PACKET_SERVERBOUND, "use_item"},
};

/* Where a live run cannot equal its recording, and why (printed with the
 * details; not a failure: the server sends the values it chose). */
static const struct {
    const char *name;
    const char *note;
} KNOWN_DIFFERENCES[] = {
    {"enchanting_lapis_and_button", "the enchantments come from the player's random "
        "enchantment seed (Player.enchantmentSeed, saved as XpSeed), so the enchanted "
        "pickaxe differs from the recording's"},
};

/* Scenarios whose recording started after a preparation step that the
 * trace does not list (tools/physics_recorder/inv_scenarios.py "prep"). */
static const char *const PREP_USE_ITEM[] = {"cartography"};

/* ---------------------------------------------------------------- utils */

#if defined(__GNUC__) || defined(__clang__)
#define LIVE_PRINTF(format_index, first_arg) \
    __attribute__((format(printf, format_index, first_arg)))
#else
#define LIVE_PRINTF(format_index, first_arg)
#endif

typedef struct StrList StrList;
static _Noreturn void die(const char *format, ...) LIVE_PRINTF(1, 2);
static void strlist_addf(StrList *list, const char *format, ...) LIVE_PRINTF(2, 3);
static void appendf(char *out, size_t size, const char *format, ...) LIVE_PRINTF(3, 4);

static _Noreturn void die(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    fputs("inventory_live: ", stderr);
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

static unsigned char *xmemdup(const unsigned char *data, size_t size)
{
    unsigned char *copy = xrealloc(NULL, size);
    if (size > 0U) memcpy(copy, data, size);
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

static void appendf(char *out, size_t size, const char *format, ...)
{
    const size_t used = strlen(out);
    if (used + 1U >= size) return;
    va_list args;
    va_start(args, format);
    vsnprintf(out + used, size - used, format, args);
    va_end(args);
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

static void strlist_clear(StrList *list)
{
    for (size_t i = 0; i < list->count; i++) free(list->items[i]);
    list->count = 0U;
}

static void strlist_free(StrList *list)
{
    strlist_clear(list);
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

static bool parse_int(const char *text, int32_t *out)
{
    char *end = NULL;
    errno = 0;
    const long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < INT32_MIN
        || value > INT32_MAX) {
        return false;
    }
    *out = (int32_t)value;
    return true;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* "-" is no bytes; *out is NULL then */
static bool parse_hex(const char *text, unsigned char **out, size_t *size)
{
    *out = NULL;
    *size = 0U;
    if (strcmp(text, "-") == 0) return true;
    const size_t length = strlen(text);
    if (length == 0U || length % 2U != 0U) return false;
    unsigned char *bytes = xrealloc(NULL, length / 2U);
    for (size_t i = 0; i < length / 2U; i++) {
        const int high = hex_digit(text[2U * i]);
        const int low = hex_digit(text[2U * i + 1U]);
        if (high < 0 || low < 0) {
            free(bytes);
            return false;
        }
        bytes[i] = (unsigned char)(high << 4 | low);
    }
    *out = bytes;
    *size = length / 2U;
    return true;
}

/* splits a trace line into words; a word starting with '#' ends the line */
static size_t split_words(char *line, char **words, size_t max)
{
    size_t count = 0U;
    char *cursor = line;
    while (count < max) {
        while (*cursor == ' ' || *cursor == '\t') cursor++;
        if (*cursor == '\0' || *cursor == '#') break;
        words[count++] = cursor;
        while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t') cursor++;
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

static int32_t floor_int(double value)
{
    return (int32_t)floor(value);
}

static uint32_t read_be32(const unsigned char *data)
{
    return (uint32_t)data[0] << 24 | (uint32_t)data[1] << 16 | (uint32_t)data[2] << 8
        | (uint32_t)data[3];
}

static uint64_t read_be64(const unsigned char *data)
{
    uint64_t value = 0U;
    for (int i = 0; i < 8; i++) value = value << 8 | data[i];
    return value;
}

static double read_be_double(const unsigned char *data)
{
    const uint64_t bits = read_be64(data);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

/* BlockPos.asLong */
static int64_t block_pos_long(int32_t x, int32_t y, int32_t z)
{
    const uint64_t packed = ((uint64_t)(uint32_t)x & 0x3FFFFFFU) << 38
        | ((uint64_t)(uint32_t)z & 0x3FFFFFFU) << 12 | ((uint64_t)(uint32_t)y & 0xFFFU);
    return (int64_t)packed;
}

/* ---------------------------------------------------------------- packets */

typedef struct {
    int32_t id;
    unsigned char *data;
    size_t size;
} Pkt;

typedef struct {
    Pkt *items;
    size_t count, capacity;
} PktList;

static void pkts_add(PktList *list, int32_t id, const unsigned char *data, size_t size)
{
    if (list->count == list->capacity) {
        list->capacity = list->capacity == 0U ? 4U : list->capacity * 2U;
        list->items = xrealloc(list->items, list->capacity * sizeof(Pkt));
    }
    Pkt *pkt = &list->items[list->count++];
    pkt->id = id;
    pkt->data = xmemdup(data, size);
    pkt->size = size;
}

static void pkts_clear(PktList *list)
{
    for (size_t i = 0; i < list->count; i++) free(list->items[i].data);
    list->count = 0U;
}

static void pkts_free(PktList *list)
{
    pkts_clear(list);
    free(list->items);
    memset(list, 0, sizeof(*list));
}

/* Canonical form of one HashedStack: HashedPatchMap entries in type id
 * order (vanilla writes identity maps, any order is valid). */
static bool canon_hashed_stack(McReader *reader, McPacket *out)
{
    bool present = false;
    if (!mc_reader_bool(reader, &present)) return false;
    mc_packet_bool(out, present);
    if (!present) return true;
    int32_t item = 0, count = 0, added = 0, removed = 0;
    if (!mc_reader_varint(reader, &item) || !mc_reader_varint(reader, &count)
        || !mc_reader_varint(reader, &added) || added < 0 || added > 256) {
        return false;
    }
    int32_t types[256], hashes[256];
    for (int32_t i = 0; i < added; i++) {
        if (!mc_reader_varint(reader, &types[i]) || !mc_reader_i32(reader, &hashes[i])) {
            return false;
        }
    }
    for (int32_t i = 1; i < added; i++) {
        for (int32_t j = i; j > 0 && types[j - 1] > types[j]; j--) {
            const int32_t t = types[j], h = hashes[j];
            types[j] = types[j - 1];
            hashes[j] = hashes[j - 1];
            types[j - 1] = t;
            hashes[j - 1] = h;
        }
    }
    mc_packet_varint(out, item);
    mc_packet_varint(out, count);
    mc_packet_varint(out, added);
    for (int32_t i = 0; i < added; i++) {
        mc_packet_varint(out, types[i]);
        mc_packet_i32(out, hashes[i]);
    }
    if (!mc_reader_varint(reader, &removed) || removed < 0 || removed > 256) return false;
    int32_t gone[256];
    for (int32_t i = 0; i < removed; i++) {
        if (!mc_reader_varint(reader, &gone[i])) return false;
    }
    for (int32_t i = 1; i < removed; i++) {
        for (int32_t j = i; j > 0 && gone[j - 1] > gone[j]; j--) {
            const int32_t t = gone[j];
            gone[j] = gone[j - 1];
            gone[j - 1] = t;
        }
    }
    mc_packet_varint(out, removed);
    for (int32_t i = 0; i < removed; i++) mc_packet_varint(out, gone[i]);
    return true;
}

/* The comparable part of a serverbound packet: container and state ids and
 * prediction sequences differ between a live run and its recording. */
static bool canon_sent(const Pkt *pkt, unsigned char *storage, size_t capacity,
    size_t *size)
{
    McPacket out;
    mc_packet_init(&out, storage, capacity);
    McReader reader;
    mc_reader_init(&reader, pkt->data, pkt->size);
    int32_t a = 0, b = 0;
    switch (pkt->id) {
    case SB_CONTAINER_CLICK: {
        int16_t slot = 0;
        int8_t button = 0;
        int32_t input = 0, changed = 0;
        if (!mc_reader_varint(&reader, &a) || !mc_reader_varint(&reader, &b)
            || !mc_reader_i16(&reader, &slot) || !mc_reader_i8(&reader, &button)
            || !mc_reader_varint(&reader, &input) || !mc_reader_varint(&reader, &changed)
            || changed < 0 || changed > 128) {
            return false;
        }
        mc_packet_i16(&out, slot);
        mc_packet_i8(&out, button);
        mc_packet_varint(&out, input);
        mc_packet_varint(&out, changed);
        for (int32_t i = 0; i < changed; i++) {
            int16_t changed_slot = 0;
            if (!mc_reader_i16(&reader, &changed_slot)) return false;
            mc_packet_i16(&out, changed_slot);
            if (!canon_hashed_stack(&reader, &out)) return false;
        }
        if (!canon_hashed_stack(&reader, &out)) return false;
        break;
    }
    case SB_CONTAINER_BUTTON:
    case SB_CONTAINER_CLOSE:
        /* container id first */
        if (!mc_reader_varint(&reader, &a)) return false;
        break;
    case SB_SLOT_STATE: {
        /* slot, container id, state */
        bool state = false;
        if (!mc_reader_varint(&reader, &a) || !mc_reader_varint(&reader, &b)
            || !mc_reader_bool(&reader, &state)) {
            return false;
        }
        mc_packet_varint(&out, a);
        mc_packet_bool(&out, state);
        break;
    }
    case SB_USE_ITEM: {
        /* hand, sequence, yaw, pitch */
        float yaw = 0.0F, pitch = 0.0F;
        if (!mc_reader_varint(&reader, &a) || !mc_reader_varint(&reader, &b)
            || !mc_reader_float(&reader, &yaw) || !mc_reader_float(&reader, &pitch)) {
            return false;
        }
        mc_packet_varint(&out, a);
        mc_packet_float(&out, yaw);
        mc_packet_float(&out, pitch);
        break;
    }
    case SB_PLAYER_ACTION: {
        /* action, position, direction, sequence */
        int64_t position = 0;
        uint8_t direction = 0U;
        if (!mc_reader_varint(&reader, &a) || !mc_reader_i64(&reader, &position)
            || !mc_reader_u8(&reader, &direction) || !mc_reader_varint(&reader, &b)) {
            return false;
        }
        mc_packet_varint(&out, a);
        mc_packet_i64(&out, position);
        mc_packet_u8(&out, direction);
        break;
    }
    default:
        mc_packet_bytes(&out, pkt->data, pkt->size);
        *size = out.length;
        return !out.failed;
    }
    if (pkt->id != SB_CONTAINER_BUTTON && pkt->id != SB_CONTAINER_CLOSE
        && mc_reader_remaining(&reader) != 0U) {
        return false;
    }
    if (pkt->id == SB_CONTAINER_BUTTON) {
        if (!mc_reader_varint(&reader, &b)) return false;
        mc_packet_varint(&out, b);
    }
    *size = out.length;
    return !out.failed;
}

static bool sent_equal(const Pkt *a, const Pkt *b)
{
    if (a->id != b->id) return false;
    unsigned char storage_a[8192], storage_b[8192];
    size_t size_a = 0U, size_b = 0U;
    if (!canon_sent(a, storage_a, sizeof(storage_a), &size_a)
        || !canon_sent(b, storage_b, sizeof(storage_b), &size_b)) {
        return a->size == b->size && memcmp(a->data, b->data, a->size) == 0;
    }
    return size_a == size_b && memcmp(storage_a, storage_b, size_a) == 0;
}

/* ---------------------------------------------------------------- stacks */

/* a stack as a trace writes it: item, count, patch bytes */
typedef struct {
    int32_t item, count;
    unsigned char *patch;
    size_t patch_size;
} RecStack;

static bool rec_stack_parse(char **words, RecStack *out)
{
    memset(out, 0, sizeof(*out));
    return parse_int(words[0], &out->item) && parse_int(words[1], &out->count)
        && parse_hex(words[2], &out->patch, &out->patch_size);
}

static void rec_stack_free(RecStack *stack)
{
    free(stack->patch);
    memset(stack, 0, sizeof(*stack));
}

/* same item and count as the recording, other components */
static bool rec_stack_patch_only(const RecStack *rec, const McItemStack *live)
{
    return live != NULL && rec->item != 0 && rec->count > 0 && live->item_id == rec->item
        && live->count == rec->count;
}

/* the trace runner's comparison: item, count and patch bytes exactly */
static bool rec_stack_equals(const RecStack *rec, const McItemStack *live)
{
    if (live == NULL) return false;
    if (rec->item == 0 || rec->count <= 0) return mc_item_stack_is_empty(live);
    return live->item_id == rec->item && live->count == rec->count
        && live->components_size == rec->patch_size
        && (rec->patch_size == 0U
            || memcmp(live->components, rec->patch, rec->patch_size) == 0);
}

static void stack_text(const McItemStack *stack, char *out, size_t size)
{
    if (stack == NULL) snprintf(out, size, "(none)");
    else if (mc_item_stack_is_empty(stack)) snprintf(out, size, "empty");
    else {
        snprintf(out, size, "%dx%d%s", (int)stack->item_id, (int)stack->count,
            stack->components_size > 0U ? "+patch" : "");
    }
}

static void rec_stack_text(const RecStack *stack, char *out, size_t size)
{
    if (stack->item == 0 || stack->count <= 0) snprintf(out, size, "empty");
    else {
        snprintf(out, size, "%dx%d%s", (int)stack->item, (int)stack->count,
            stack->patch_size > 0U ? "+patch" : "");
    }
}

static void stack_copy(McItemStack *dst, const McItemStack *src)
{
    McError error;
    if (src == NULL) {
        mc_item_stack_clear(dst);
        return;
    }
    if (!mc_item_stack_copy(dst, src, &error)) mc_item_stack_clear(dst);
}

static bool stack_same(const McItemStack *a, const McItemStack *b)
{
    if (a == NULL || b == NULL) return a == b;
    if (mc_item_stack_is_empty(a) || mc_item_stack_is_empty(b)) {
        return mc_item_stack_is_empty(a) && mc_item_stack_is_empty(b);
    }
    return mc_item_stack_matches(a, b);
}

/* ---------------------------------------------------------------- scenario */

typedef enum {
    EXP_MENU,
    EXP_SLOT,
    EXP_CARRIED,
    EXP_SELECTED,
    EXP_ITEM
} ExpectKind;

typedef struct {
    ExpectKind kind;
    int32_t container, slot, menu_type;
    RecStack stack;
} Expect;

typedef struct {
    Expect *items;
    size_t count, capacity;
} ExpectList;

static Expect *expects_add(ExpectList *list)
{
    if (list->count == list->capacity) {
        list->capacity = list->capacity == 0U ? 64U : list->capacity * 2U;
        list->items = xrealloc(list->items, list->capacity * sizeof(Expect));
    }
    Expect *expect = &list->items[list->count++];
    memset(expect, 0, sizeof(*expect));
    return expect;
}

static void expects_free(ExpectList *list)
{
    for (size_t i = 0; i < list->count; i++) rec_stack_free(&list->items[i].stack);
    free(list->items);
    memset(list, 0, sizeof(*list));
}

typedef enum {
    STEP_TICK,
    STEP_ACTION,
    STEP_USE_BLOCK,
    STEP_USE_ENTITY,
    STEP_SERVER,
    STEP_INJECT,
    STEP_SNEAK
} StepKind;

typedef struct {
    StepKind kind;
    char *text;                 /* the action line, or the console command */
    PktList sends;              /* the real client's packets for this action */
    int32_t expected_result;
    bool hold_use;              /* use: the key stays down until a release */
    bool clean;                 /* no packet between the action and its expects */
    unsigned char *payload;     /* use_block / use_entity / inject: recorded payload */
    size_t payload_size;
    int32_t packet_id;          /* inject: the clientbound packet id */
    bool sneak_down;            /* sneak: the key goes down (or up) */
    ExpectList expects;         /* the real client's state after the action */
} Step;

/* An inventory packet the real client received after the menu opened. */
enum { ROLE_INVENTORY = 0, ROLE_MENU = 1, ROLE_CURSOR = 2, ROLE_ITEMS = 3 };

typedef struct {
    int32_t kind, role, slot;
} InvKey;

typedef struct {
    int32_t x, y, z, state;
} Block;

typedef struct {
    char *name;
    char *description;
    StrList console;
    double x, y, z;
    float yaw, pitch;
    int32_t game_mode, held;
    Block *blocks;
    size_t block_count;
    Step *steps;
    size_t step_count, step_capacity;
    InvKey *keys;
    size_t key_count;
    unsigned char *start_content;   /* the real client's container 0 at begin */
    size_t start_content_size;
    ExpectList final;
    size_t ticks, actions;
    bool prep_use_item;
} Scenario;

static Step *scenario_step(Scenario *s, StepKind kind)
{
    if (s->step_count == s->step_capacity) {
        s->step_capacity = s->step_capacity == 0U ? 64U : s->step_capacity * 2U;
        s->steps = xrealloc(s->steps, s->step_capacity * sizeof(Step));
    }
    Step *step = &s->steps[s->step_count++];
    memset(step, 0, sizeof(*step));
    step->kind = kind;
    step->expected_result = 1;
    return step;
}

static void scenario_key(Scenario *s, int32_t kind, int32_t role, int32_t slot)
{
    for (size_t i = 0; i < s->key_count; i++) {
        if (s->keys[i].kind == kind && s->keys[i].role == role && s->keys[i].slot == slot) {
            return;
        }
    }
    s->keys = xrealloc(s->keys, (s->key_count + 1U) * sizeof(InvKey));
    s->keys[s->key_count++] = (InvKey){kind, role, slot};
}

static bool scenario_has_key(const Scenario *s, int32_t kind, int32_t role, int32_t slot)
{
    for (size_t i = 0; i < s->key_count; i++) {
        if (s->keys[i].kind == kind && s->keys[i].role == role && s->keys[i].slot == slot) {
            return true;
        }
    }
    return false;
}

static void scenario_free(Scenario *s)
{
    free(s->name);
    free(s->description);
    strlist_free(&s->console);
    free(s->blocks);
    for (size_t i = 0; i < s->step_count; i++) {
        free(s->steps[i].text);
        pkts_free(&s->steps[i].sends);
        free(s->steps[i].payload);
        expects_free(&s->steps[i].expects);
    }
    free(s->steps);
    free(s->keys);
    free(s->start_content);
    expects_free(&s->final);
    memset(s, 0, sizeof(*s));
}

/* the key of one received inventory packet; false for other packets */
static bool inventory_packet_key(int32_t id, const unsigned char *payload, size_t size,
    int32_t *role, int32_t *slot, int32_t *container)
{
    McReader reader;
    mc_reader_init(&reader, payload, size);
    int32_t c = 0, state = 0;
    int16_t index = 0;
    *container = 0;
    switch (id) {
    case CB_CONTAINER_CONTENT:
        if (!mc_reader_varint(&reader, &c)) return false;
        *container = c;
        *role = c == 0 ? ROLE_INVENTORY : ROLE_MENU;
        *slot = -1;
        return true;
    case CB_CONTAINER_SLOT:
        if (!mc_reader_varint(&reader, &c) || !mc_reader_varint(&reader, &state)
            || !mc_reader_i16(&reader, &index)) {
            return false;
        }
        *container = c;
        *role = c == 0 ? ROLE_INVENTORY : ROLE_MENU;
        *slot = index;
        return true;
    case CB_SET_CURSOR:
        *role = ROLE_CURSOR;
        *slot = -1;
        return true;
    case CB_SET_PLAYER_INVENTORY:
        if (!mc_reader_varint(&reader, &c)) return false;
        *role = ROLE_ITEMS;
        *slot = c;
        return true;
    default:
        return false;
    }
}

static const char *ACTIONS[] = {
    "click", "button", "close", "trade", "rename", "beacon", "slot_state", "hotbar",
    "swap_offhand", "drop", "use", "release", "pick_block", "pick_entity", "creative",
};

static bool is_action(const char *word)
{
    for (size_t i = 0; i < sizeof(ACTIONS) / sizeof(ACTIONS[0]); i++) {
        if (strcmp(word, ACTIONS[i]) == 0) return true;
    }
    return false;
}

/* the "cmd" string of a recorder step {"do":"server","cmd":"..."} */
static char *json_cmd(const char *line)
{
    const char *key = strstr(line, "\"cmd\":\"");
    if (key == NULL) return NULL;
    key += 7;
    char *out = xrealloc(NULL, strlen(key) + 1U);
    size_t n = 0U;
    for (const char *p = key; *p != '\0' && *p != '"'; p++) {
        if (*p == '\\' && p[1] != '\0') p++;
        out[n++] = *p;
    }
    out[n] = '\0';
    return out;
}

static bool parse_expect(char **w, size_t n, ExpectList *list)
{
    Expect *e = NULL;
    if (strcmp(w[0], "expect_menu") == 0 && n == 4U) {
        e = expects_add(list);
        e->kind = EXP_MENU;
        return parse_int(w[1], &e->container) && parse_int(w[2], &e->menu_type);
    }
    if (strcmp(w[0], "expect_slot") == 0 && n == 6U) {
        e = expects_add(list);
        e->kind = EXP_SLOT;
        return parse_int(w[1], &e->container) && parse_int(w[2], &e->slot)
            && rec_stack_parse(w + 3, &e->stack);
    }
    if (strcmp(w[0], "expect_carried") == 0 && n == 4U) {
        e = expects_add(list);
        e->kind = EXP_CARRIED;
        return rec_stack_parse(w + 1, &e->stack);
    }
    if (strcmp(w[0], "expect_selected") == 0 && n == 2U) {
        e = expects_add(list);
        e->kind = EXP_SELECTED;
        return parse_int(w[1], &e->slot);
    }
    if (strcmp(w[0], "expect_item") == 0 && n == 5U) {
        e = expects_add(list);
        e->kind = EXP_ITEM;
        return parse_int(w[1], &e->slot) && rec_stack_parse(w + 2, &e->stack);
    }
    return true;    /* expect_data, expect_hash: not compared live */
}

static bool load_trace(Scenario *s, const char *directory, const char *name,
    const char *user, char *error, size_t error_size)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.trace", directory, name);
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        snprintf(error, error_size, "cannot open %s", path);
        return false;
    }
    memset(s, 0, sizeof(*s));
    s->name = xstrdup(name);
    s->held = 0;
    for (size_t i = 0; i < sizeof(PREP_USE_ITEM) / sizeof(PREP_USE_ITEM[0]); i++) {
        if (strcmp(name, PREP_USE_ITEM[i]) == 0) s->prep_use_item = true;
    }
    char *line = xrealloc(NULL, LIVE_LINE_SIZE);
    bool begun = false, in_final = false, ok = true, have_player = false;
    size_t last_action = SIZE_MAX;
    bool pending_use = false;
    bool injecting = false;     /* packet lines of a "#@ client inject" */
    StepKind pending_kind = STEP_USE_BLOCK;
    int32_t pending_open = -1;
    size_t number = 0U;
    while (ok && fgets(line, LIVE_LINE_SIZE, file) != NULL) {
        number++;
        chomp(line);
        if (strncmp(line, "# console: ", 11) == 0 && !begun) {
            /* the recording's commands name the recorder's player */
            char command[2048] = "";
            const char *p = line + 11;
            while (*p != '\0') {
                const char *at = strstr(p, "PhysBot2");
                if (at == NULL) {
                    appendf(command, sizeof(command), "%s", p);
                    break;
                }
                appendf(command, sizeof(command), "%.*s%s", (int)(at - p), p, user);
                p = at + 8;
            }
            strlist_add(&s->console, command);
            continue;
        }
        if (strncmp(line, "#@ ", 3) == 0) {
            const char *annotation = line + 3;
            if (!begun) continue;
            injecting = false;
            if (strncmp(annotation, "client inject ", 14) == 0) {
                injecting = true;
            } else if (strcmp(annotation, "client sneak down") == 0
                       || strcmp(annotation, "client sneak up") == 0) {
                Step *step = scenario_step(s, STEP_SNEAK);
                step->sneak_down = strcmp(annotation, "client sneak down") == 0;
            } else if (strncmp(annotation, "client use_block ", 17) == 0) {
                pending_use = true;
                pending_kind = STEP_USE_BLOCK;
            } else if (strncmp(annotation, "client use_entity ", 18) == 0) {
                pending_use = true;
                pending_kind = STEP_USE_ENTITY;
            } else if (strncmp(annotation, "client-send ", 12) == 0 && pending_use) {
                char copy[4096];
                snprintf(copy, sizeof(copy), "%s", annotation + 12);
                char *w[4];
                const size_t n = split_words(copy, w, 4);
                int32_t id = 0;
                if (n < 2U || !parse_int(w[0], &id)
                    || id != (pending_kind == STEP_USE_BLOCK ? SB_USE_ITEM_ON : SB_INTERACT)) {
                    ok = false;
                    break;
                }
                Step *step = scenario_step(s, pending_kind);
                if (!parse_hex(w[1], &step->payload, &step->payload_size)) ok = false;
                pending_use = false;
                last_action = SIZE_MAX;
            } else if (strncmp(annotation, "step ", 5) == 0
                       && strstr(annotation, "\"do\":\"server\"") != NULL) {
                char *command = json_cmd(annotation);
                if (command == NULL) {
                    ok = false;
                    break;
                }
                Step *step = scenario_step(s, STEP_SERVER);
                step->text = command;
                last_action = SIZE_MAX;
            }
            continue;
        }
        if (strcmp(line, "# final state") == 0) {
            in_final = true;
            continue;
        }
        if (line[0] == '#' && s->description == NULL && number <= 4U
            && strncmp(line, "# Recorded by", 13) != 0
            && strncmp(line, "# Lines starting", 16) != 0) {
            s->description = xstrdup(line + 2);
        }
        char *w[LIVE_MAX_WORDS];
        char *copy = line;
        const size_t n = split_words(copy, w, LIVE_MAX_WORDS);
        if (n == 0U) continue;
        if (injecting && strcmp(w[0], "packet") == 0 && n == 3U) {
            /* built by the recorder for a menu no vanilla server opens: the
             * bot applies it to its own inventory at the same point */
            Step *step = scenario_step(s, STEP_INJECT);
            if (!parse_int(w[1], &step->packet_id)
                || !parse_hex(w[2], &step->payload, &step->payload_size)) {
                ok = false;
                break;
            }
            continue;
        }
        injecting = false;
        if (!begun) {
            if (strcmp(w[0], "player") == 0 && n == 6U) {
                have_player = parse_hex_double(w[1], &s->x) && parse_hex_double(w[2], &s->y)
                    && parse_hex_double(w[3], &s->z) && parse_hex_float(w[4], &s->yaw)
                    && parse_hex_float(w[5], &s->pitch);
                ok = have_player;
            } else if (strcmp(w[0], "gamemode") == 0 && n == 2U) {
                ok = parse_int(w[1], &s->game_mode);
            } else if (strcmp(w[0], "held") == 0 && n == 2U) {
                ok = parse_int(w[1], &s->held);
            } else if (strcmp(w[0], "block") == 0 && n == 5U) {
                s->blocks = xrealloc(s->blocks, (s->block_count + 1U) * sizeof(Block));
                Block *b = &s->blocks[s->block_count++];
                ok = parse_int(w[1], &b->x) && parse_int(w[2], &b->y) && parse_int(w[3], &b->z)
                    && parse_int(w[4], &b->state);
            } else if (strcmp(w[0], "packet") == 0 && n == 3U && strcmp(w[1], "18") == 0) {
                free(s->start_content);
                ok = parse_hex(w[2], &s->start_content, &s->start_content_size);
            } else if (strcmp(w[0], "begin") == 0) {
                begun = true;
            }
            continue;
        }
        if (in_final) {
            if (strncmp(w[0], "expect_", 7) == 0) ok = parse_expect(w, n, &s->final);
            continue;
        }
        if (strcmp(w[0], "end") == 0) break;
        if (strcmp(w[0], "tick") == 0) {
            scenario_step(s, STEP_TICK);
            s->ticks++;
            last_action = SIZE_MAX;
        } else if (is_action(w[0])) {
            /* the step keeps the words joined by single spaces */
            char text[4096] = "";
            for (size_t i = 0; i < n; i++) appendf(text, sizeof(text), "%s%s", i > 0U ? " " : "", w[i]);
            Step *step = scenario_step(s, STEP_ACTION);
            step->text = xstrdup(text);
            step->clean = true;
            s->actions++;
            last_action = s->step_count - 1U;
        } else if (strcmp(w[0], "send") == 0 && n == 3U) {
            int32_t id = 0;
            unsigned char *bytes = NULL;
            size_t size = 0U;
            if (!parse_int(w[1], &id) || !parse_hex(w[2], &bytes, &size)) {
                ok = false;
                break;
            }
            if (last_action != SIZE_MAX) pkts_add(&s->steps[last_action].sends, id, bytes, size);
            free(bytes);
        } else if (strcmp(w[0], "result") == 0 && n == 2U) {
            if (last_action != SIZE_MAX) {
                ok = parse_int(w[1], &s->steps[last_action].expected_result);
            }
        } else if (strncmp(w[0], "expect_", 7) == 0) {
            if (last_action != SIZE_MAX && s->steps[last_action].clean) {
                ok = parse_expect(w, n, &s->steps[last_action].expects);
            }
        } else if (strcmp(w[0], "packet") == 0 && n == 3U) {
            int32_t id = 0;
            unsigned char *bytes = NULL;
            size_t size = 0U;
            if (!parse_int(w[1], &id) || !parse_hex(w[2], &bytes, &size)) {
                ok = false;
                break;
            }
            if (last_action != SIZE_MAX) s->steps[last_action].clean = false;
            int32_t role = 0, slot = 0, container = 0;
            if (id == CB_OPEN_SCREEN) {
                McReader reader;
                mc_reader_init(&reader, bytes, size);
                if (!mc_reader_varint(&reader, &pending_open)) pending_open = -1;
            } else if (inventory_packet_key(id, bytes, size, &role, &slot, &container)) {
                if (id == CB_CONTAINER_CONTENT && container == pending_open) {
                    pending_open = -1;   /* the menu's first content */
                } else {
                    scenario_key(s, id, role, slot);
                }
            }
            free(bytes);
        }
    }
    if (ok && ferror(file)) ok = false;
    free(line);
    fclose(file);
    if (!ok) {
        snprintf(error, error_size, "%s:%zu: cannot parse", path, number);
        return false;
    }
    if (!have_player || !begun) {
        snprintf(error, error_size, "%s: no player line or no begin", path);
        return false;
    }
    /* a use held down until a later release (a shield) */
    for (size_t i = 0; i < s->step_count; i++) {
        Step *step = &s->steps[i];
        if (step->kind != STEP_ACTION || strcmp(step->text, "use") != 0) continue;
        for (size_t j = i + 1U; j < s->step_count; j++) {
            const Step *later = &s->steps[j];
            if (later->kind != STEP_ACTION) continue;
            if (strcmp(later->text, "release") == 0) step->hold_use = true;
            if (strcmp(later->text, "use") == 0 || strcmp(later->text, "release") == 0) break;
        }
    }
    if (s->description == NULL) s->description = xstrdup("");
    return true;
}

/* ---------------------------------------------------------------- observer */

typedef struct {
    int32_t x, z;
    unsigned char *data;
    size_t size;
    bool loaded;
    uint64_t serial;
} ObsChunk;

/* A LOW McClient that reads the light data the server sends. */
typedef struct {
    McClient *client;
    const char *user;
    bool failed;
    char reason[256];
    ObsChunk *chunks;
    size_t count, capacity;
    uint64_t serial;
} Observer;

static ObsChunk *observer_chunk(Observer *o, int32_t x, int32_t z, bool create)
{
    for (size_t i = 0; i < o->count; i++) {
        if (o->chunks[i].x == x && o->chunks[i].z == z) return &o->chunks[i];
    }
    if (!create) return NULL;
    if (o->count == o->capacity) {
        o->capacity = o->capacity == 0U ? 64U : o->capacity * 2U;
        o->chunks = xrealloc(o->chunks, o->capacity * sizeof(ObsChunk));
    }
    ObsChunk *chunk = &o->chunks[o->count++];
    memset(chunk, 0, sizeof(*chunk));
    chunk->x = x;
    chunk->z = z;
    return chunk;
}

static void observer_on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size)
{
    Observer *o = userdata;
    if (state != MC_STATE_PLAY) return;
    if (id == CB_CHUNK && size >= 8U) {
        ObsChunk *chunk = observer_chunk(o, (int32_t)read_be32(payload),
            (int32_t)read_be32(payload + 4), true);
        free(chunk->data);
        chunk->data = xmemdup(payload, size);
        chunk->size = size;
        chunk->loaded = true;
        chunk->serial = ++o->serial;
    } else if (id == CB_FORGET_CHUNK && size >= 8U) {
        const uint64_t packed = read_be64(payload);
        ObsChunk *chunk = observer_chunk(o, (int32_t)(uint32_t)(packed & 0xFFFFFFFFU),
            (int32_t)(uint32_t)(packed >> 32), false);
        if (chunk != NULL) chunk->loaded = false;
    } else if (id == CB_DISCONNECT) {
        o->failed = true;
        snprintf(o->reason, sizeof(o->reason), "kicked");
    }
}

static void observer_poll(Observer *o)
{
    if (o == NULL || o->client == NULL || o->failed) return;
    char error[256] = "";
    for (int i = 0; i < 512; i++) {
        const int polled = mc_client_poll(o->client, 0U, error, sizeof(error));
        if (polled < 0) {
            o->failed = true;
            snprintf(o->reason, sizeof(o->reason), "poll: %s", error);
            return;
        }
        if (polled == 0) return;
    }
}

static void observer_free(Observer *o)
{
    if (o->client != NULL) {
        mc_client_disconnect(o->client);
        mc_client_destroy(o->client);
    }
    for (size_t i = 0; i < o->count; i++) free(o->chunks[i].data);
    free(o->chunks);
    memset(o, 0, sizeof(*o));
}

/* The light arrays of one level_chunk_with_light packet. */
typedef struct {
    McBytes masks[4];       /* sky, block, empty sky, empty block */
    const unsigned char *sky[LIGHT_SECTION_COUNT];
    const unsigned char *block[LIGHT_SECTION_COUNT];
} ChunkLight;

static bool bitset_get(McBytes set, int32_t index)
{
    const size_t byte = (size_t)index / 8U;
    return index >= 0 && byte < set.size && ((set.data[byte] >> (index % 8)) & 1U) != 0U;
}

static bool chunk_light_parse(const ObsChunk *chunk, ChunkLight *light, char *error,
    size_t error_size)
{
    memset(light, 0, sizeof(*light));
    McChunkEnvelope envelope;
    McPacketFamily family;
    McError decode_error;
    if (mc_decode_packet(MC_MEDIUM_PROTOCOL, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, CB_CHUNK,
            chunk->data, chunk->size, MC_DECODE_STRICT, &envelope, sizeof(envelope), &family,
            &decode_error) != 0) {
        snprintf(error, error_size, "chunk %d %d: %s", (int)chunk->x, (int)chunk->z,
            mc_error_name(decode_error.code));
        return false;
    }
    McReader reader;
    mc_reader_init(&reader, envelope.light_data.data, envelope.light_data.size);
    for (int i = 0; i < 4; i++) {
        if (!mc_reader_buffer_varint(&reader, &light->masks[i])) {
            snprintf(error, error_size, "chunk %d %d: light masks", (int)chunk->x, (int)chunk->z);
            return false;
        }
    }
    for (int layer = 0; layer < 2; layer++) {
        int32_t count = 0;
        if (!mc_reader_varint(&reader, &count) || count < 0) return false;
        int32_t section = 0;
        for (int32_t i = 0; i < count; i++) {
            McBytes array;
            if (!mc_reader_buffer_varint(&reader, &array) || array.size != 2048U) {
                snprintf(error, error_size, "chunk %d %d: light array", (int)chunk->x,
                    (int)chunk->z);
                return false;
            }
            while (section < LIGHT_SECTION_COUNT && !bitset_get(light->masks[layer], section)) {
                section++;
            }
            if (section >= LIGHT_SECTION_COUNT) {
                snprintf(error, error_size, "chunk %d %d: light mask", (int)chunk->x,
                    (int)chunk->z);
                return false;
            }
            if (layer == 0) light->sky[section] = array.data;
            else light->block[section] = array.data;
            section++;
        }
    }
    return true;
}

/* DataLayer.get; -1 when the server sent no data for the section (sky) */
static int chunk_light_value(const ChunkLight *light, bool sky, int32_t x, int32_t y,
    int32_t z)
{
    const int32_t section = (y >> 4) - LIGHT_MIN_SECTION;
    if (section < 0 || section >= LIGHT_SECTION_COUNT) return -1;
    const unsigned char *data = sky ? light->sky[section] : light->block[section];
    if (data == NULL) {
        /* an empty layer is all 0; BlockLightSectionStorage reads a missing
         * one as 0, SkyLightSectionStorage looks above it (not compared) */
        if (bitset_get(light->masks[sky ? 2 : 3], section)) return 0;
        return sky ? -1 : 0;
    }
    const int32_t index = (y & 15) << 8 | (z & 15) << 4 | (x & 15);
    return (data[index >> 1] >> ((index & 1) * 4)) & 15;
}

/* ---------------------------------------------------------------- bot */

typedef struct {
    int32_t id;
    double x, y, z;
} Entity;

typedef struct {
    McItemStack inventory_menu[MC_INVENTORY_MENU_SIZE];
    McItemStack menu[LIVE_MAX_MENU_SLOTS];
    int32_t menu_id, menu_slots;
    McItemStack carried;
    McItemStack items[MC_INVENTORY_SIZE];
} Snapshot;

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
    uint64_t ticks;
    int32_t entity_id;
    bool spawned;
    unsigned positions;
    bool disconnected;
    char disconnect_reason[256];
    int marker;
    int32_t sequence;           /* BlockStatePredictionHandler: last sequence used */
    bool hold_use;
    bool sneak;                 /* the sneak key, released when a screen opens */
    bool fixed_rotation;
    float yaw, pitch;
    Entity *entities;
    size_t entity_count, entity_capacity;
    uint64_t last_inventory_packet;
    PktList sent;               /* serverbound packets of the current action */
    bool self_check;            /* --self-check: every container_click stale */
    /* monitoring of one scenario */
    const Scenario *scenario;
    size_t action_index;
    int32_t pending_open;
    unsigned server_updates, corrections;
    StrList details;
    Snapshot snap;
    Observer *observer;
} Bot;

static void snapshot_init(Snapshot *snap)
{
    for (size_t i = 0; i < MC_INVENTORY_MENU_SIZE; i++) mc_item_stack_init(&snap->inventory_menu[i]);
    for (size_t i = 0; i < LIVE_MAX_MENU_SLOTS; i++) mc_item_stack_init(&snap->menu[i]);
    for (size_t i = 0; i < MC_INVENTORY_SIZE; i++) mc_item_stack_init(&snap->items[i]);
    mc_item_stack_init(&snap->carried);
    snap->menu_id = 0;
    snap->menu_slots = 0;
}

static void snapshot_free(Snapshot *snap)
{
    for (size_t i = 0; i < MC_INVENTORY_MENU_SIZE; i++) mc_item_stack_clear(&snap->inventory_menu[i]);
    for (size_t i = 0; i < LIVE_MAX_MENU_SLOTS; i++) mc_item_stack_clear(&snap->menu[i]);
    for (size_t i = 0; i < MC_INVENTORY_SIZE; i++) mc_item_stack_clear(&snap->items[i]);
    mc_item_stack_clear(&snap->carried);
}

static void snapshot_take(Bot *bot)
{
    Snapshot *snap = &bot->snap;
    const McInventory *inv = bot->inv;
    for (int32_t i = 0; i < MC_INVENTORY_MENU_SIZE; i++) {
        stack_copy(&snap->inventory_menu[i], mc_inventory_slot(inv, 0, i));
    }
    McMenuInfo menu;
    mc_inventory_menu(inv, &menu);
    snap->menu_id = menu.container_id;
    snap->menu_slots = menu.slot_count < LIVE_MAX_MENU_SLOTS ? menu.slot_count : LIVE_MAX_MENU_SLOTS;
    for (int32_t i = 0; i < LIVE_MAX_MENU_SLOTS; i++) {
        if (menu.container_id != 0 && i < snap->menu_slots) {
            stack_copy(&snap->menu[i], mc_inventory_slot(inv, menu.container_id, i));
        } else {
            mc_item_stack_clear(&snap->menu[i]);
        }
    }
    stack_copy(&snap->carried, mc_inventory_carried(inv));
    for (int32_t i = 0; i < MC_INVENTORY_SIZE; i++) stack_copy(&snap->items[i], mc_inventory_item(inv, i));
}

/* the slot a packet changed, as "before -> after"; false when unchanged */
static bool snapshot_changed(Bot *bot, int32_t id, int32_t container, int32_t slot,
    char *out, size_t size)
{
    const Snapshot *snap = &bot->snap;
    const McInventory *inv = bot->inv;
    char before[64], after[64];
    out[0] = '\0';
    if (id == CB_SET_CURSOR || (id == CB_CONTAINER_CONTENT && container == 0
                                && !stack_same(&snap->carried, mc_inventory_carried(inv)))) {
        if (stack_same(&snap->carried, mc_inventory_carried(inv))) return false;
        stack_text(&snap->carried, before, sizeof(before));
        stack_text(mc_inventory_carried(inv), after, sizeof(after));
        snprintf(out, size, "carried %s -> %s", before, after);
        return true;
    }
    if (id == CB_SET_PLAYER_INVENTORY) {
        if (slot < 0 || slot >= MC_INVENTORY_SIZE) return false;
        if (stack_same(&snap->items[slot], mc_inventory_item(inv, slot))) return false;
        stack_text(&snap->items[slot], before, sizeof(before));
        stack_text(mc_inventory_item(inv, slot), after, sizeof(after));
        snprintf(out, size, "item %d %s -> %s", (int)slot, before, after);
        return true;
    }
    const int32_t first = id == CB_CONTAINER_CONTENT ? 0 : slot;
    const int32_t last = id == CB_CONTAINER_CONTENT
        ? (container == 0 ? MC_INVENTORY_MENU_SIZE : snap->menu_slots) - 1 : slot;
    for (int32_t i = first; i <= last; i++) {
        const McItemStack *old = NULL;
        if (container == 0 && i >= 0 && i < MC_INVENTORY_MENU_SIZE) old = &snap->inventory_menu[i];
        else if (container == snap->menu_id && i >= 0 && i < snap->menu_slots) old = &snap->menu[i];
        if (old == NULL) continue;
        const McItemStack *now = mc_inventory_slot(inv, container, i);
        if (now == NULL || stack_same(old, now)) continue;
        stack_text(old, before, sizeof(before));
        stack_text(now, after, sizeof(after));
        snprintf(out, size, "slot %d %s -> %s", (int)i, before, after);
        return true;
    }
    if (id == CB_CONTAINER_CONTENT && !stack_same(&snap->carried, mc_inventory_carried(inv))) {
        stack_text(&snap->carried, before, sizeof(before));
        stack_text(mc_inventory_carried(inv), after, sizeof(after));
        snprintf(out, size, "carried %s -> %s", before, after);
        return true;
    }
    return false;
}

static const char *packet_label(int32_t id)
{
    switch (id) {
    case CB_CONTAINER_CONTENT: return "container_set_content";
    case CB_CONTAINER_SLOT: return "container_set_slot";
    case CB_SET_CURSOR: return "set_cursor_item";
    case CB_SET_PLAYER_INVENTORY: return "set_player_inventory";
    default: return "?";
    }
}

/* classifies one inventory packet received while a scenario runs (the
 * session applied it already; the snapshot is the state before it) */
static void bot_classify(Bot *bot, int32_t id, const unsigned char *payload, size_t size)
{
    int32_t role = 0, slot = 0, container = 0;
    if (!inventory_packet_key(id, payload, size, &role, &slot, &container)) return;
    if (id == CB_CONTAINER_CONTENT && container == bot->pending_open) {
        bot->pending_open = -1;     /* the menu's first content */
        snapshot_take(bot);
        return;
    }
    char change[160];
    const bool changed = snapshot_changed(bot, id, container, slot, change, sizeof(change));
    if (scenario_has_key(bot->scenario, id, role, slot)) {
        bot->server_updates++;
    } else {
        bot->corrections++;
        static const char *const ROLES[] = {"inventory menu", "menu", "cursor", "inventory"};
        char where[64];
        if (slot >= 0) snprintf(where, sizeof(where), "%s slot %d", ROLES[role], (int)slot);
        else snprintf(where, sizeof(where), "%s", ROLES[role]);
        strlist_addf(&bot->details, "after action %zu: %s (%s) %s", bot->action_index,
            packet_label(id), where,
            changed ? change : "changed nothing the client had (hash or state id)");
    }
    snapshot_take(bot);
}

static void bot_on_packet(void *userdata, McState state, int32_t id,
    const unsigned char *payload, size_t size)
{
    Bot *bot = userdata;
    if (state != MC_STATE_PLAY) return;
    McReader reader;
    mc_reader_init(&reader, payload, size);
    if (id == CB_LOGIN && size >= 4U) {
        bot->entity_id = (int32_t)read_be32(payload);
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
    } else if (id == CB_SPAWN_ENTITY) {
        int32_t entity = 0, type = 0;
        McBytes uuid;
        if (mc_reader_varint(&reader, &entity) && mc_reader_bytes(&reader, 16U, &uuid)
            && mc_reader_varint(&reader, &type) && mc_reader_remaining(&reader) >= 24U) {
            if (bot->entity_count == bot->entity_capacity) {
                bot->entity_capacity = bot->entity_capacity == 0U ? 16U : bot->entity_capacity * 2U;
                bot->entities = xrealloc(bot->entities, bot->entity_capacity * sizeof(Entity));
            }
            const unsigned char *at = payload + (size - mc_reader_remaining(&reader));
            bot->entities[bot->entity_count++] = (Entity){entity, read_be_double(at),
                read_be_double(at + 8), read_be_double(at + 16)};
        }
    } else if (id == CB_REMOVE_ENTITIES) {
        int32_t count = 0;
        if (mc_reader_varint(&reader, &count)) {
            for (int32_t i = 0; i < count; i++) {
                int32_t entity = 0;
                if (!mc_reader_varint(&reader, &entity)) break;
                for (size_t j = 0; j < bot->entity_count; j++) {
                    if (bot->entities[j].id == entity) {
                        bot->entities[j] = bot->entities[--bot->entity_count];
                        break;
                    }
                }
            }
        }
    }
    if (id == CB_CONTAINER_CONTENT || id == CB_CONTAINER_SLOT || id == CB_SET_CURSOR
        || id == CB_SET_PLAYER_INVENTORY || id == CB_SET_HELD_SLOT || id == CB_OPEN_SCREEN
        || id == CB_CONTAINER_CLOSE) {
        bot->last_inventory_packet = bot->ticks;
    }
    if (bot->scenario == NULL) return;
    if (id == CB_OPEN_SCREEN) {
        int32_t container = -1;
        mc_reader_init(&reader, payload, size);
        if (mc_reader_varint(&reader, &container)) bot->pending_open = container;
        return;
    }
    if (id == CB_CONTAINER_CLOSE) {
        snapshot_take(bot);
        return;
    }
    bot_classify(bot, id, payload, size);
}

/* McPacketOutFn of the actions: records, then sends through the session client */
static void bot_sink(void *userdata, int32_t id, const unsigned char *payload, size_t size)
{
    Bot *bot = userdata;
    pkts_add(&bot->sent, id, payload, size);
    unsigned char stale[8192];
    if (id == SB_CONTAINER_CLICK && bot->self_check && size + 8U <= sizeof(stale)) {
        /* a wrong state id: the server must answer with broadcastFullState */
        McReader reader;
        mc_reader_init(&reader, payload, size);
        int32_t container = 0, state = 0;
        if (mc_reader_varint(&reader, &container) && mc_reader_varint(&reader, &state)) {
            const size_t rest = mc_reader_remaining(&reader);
            McPacket packet;
            mc_packet_init(&packet, stale, sizeof(stale));
            mc_packet_varint(&packet, container);
            mc_packet_varint(&packet, state + 7);
            mc_packet_bytes(&packet, payload + (size - rest), rest);
            if (!packet.failed) {
                payload = packet.data;
                size = packet.length;
            }
        }
    }
    if (id == SB_USE_ITEM) {
        McReader reader;
        mc_reader_init(&reader, payload, size);
        int32_t hand = 0, sequence = 0;
        if (mc_reader_varint(&reader, &hand) && mc_reader_varint(&reader, &sequence)
            && sequence > bot->sequence) {
            bot->sequence = sequence;
        }
    }
    char error[256] = "";
    if (mc_client_send(mc_session_client(bot->session), id, payload, size, error,
            sizeof(error)) != 0) {
        bot->disconnected = true;
        snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason), "send: %s", error);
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

/* polls packets until the next 50 ms tick boundary (Minecraft.runTick
 * handles packets, then ticks); the observer is polled in between */
static bool bot_wait(Bot *bot)
{
    char error[512] = {0};
    for (;;) {
        observer_poll(bot->observer);
        const int64_t now = now_ms();
        if (now >= bot->next_tick) {
            if (now - bot->next_tick > 250) bot->next_tick = now; /* fell behind */
            break;
        }
        int64_t wait = bot->next_tick - now;
        if (bot->observer != NULL && bot->observer->client != NULL && wait > 5) wait = 5;
        const int polled = mc_session_poll(bot->session, (uint32_t)wait, error, sizeof(error));
        if (polled < 0) {
            if (!bot->disconnected) {
                bot->disconnected = true;
                snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason), "poll: %s",
                    error);
            }
            return false;
        }
    }
    bot->next_tick += LIVE_TICK_MS;
    return !bot->disconnected;
}

/* one client tick: the keys are none but use (held for a shield) and sneak
 * (held for a mount's inventory), the camera keeps the scenario's rotation
 * or the player's */
static bool bot_tick(Bot *bot)
{
    if (!bot_wait(bot)) return false;
    McPlayerInput input;
    memset(&input, 0, sizeof(input));
    if (bot->sneak) {
        /* Minecraft.setScreen: a screen that opens releases every key
         * (KeyMapping.releaseAll), so the server stops seeing the sneak */
        McMenuInfo menu;
        mc_inventory_menu(bot->inv, &menu);
        if (menu.container_id != 0) bot->sneak = false;
    }
    input.shift = bot->sneak;
    if (bot->fixed_rotation) {
        input.yaw = bot->yaw;
        input.pitch = bot->pitch;
    } else {
        McPlayerState state;
        mc_local_player_state(mc_session_player(bot->session), &state);
        input.yaw = state.yaw;
        input.pitch = state.pitch;
    }
    input.use = bot->hold_use;
    char error[512] = {0};
    if (mc_session_tick(bot->session, &input, error, sizeof(error)) != 0) {
        bot->disconnected = true;
        snprintf(bot->disconnect_reason, sizeof(bot->disconnect_reason), "tick: %s", error);
        return false;
    }
    bot->ticks++;
    log_sync(bot);
    if (bot->scenario != NULL) snapshot_take(bot);
    return !bot->disconnected;
}

static bool bot_ticks(Bot *bot, int count)
{
    for (int i = 0; i < count; i++) {
        if (!bot_tick(bot)) return false;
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
        snprintf(marker, sizeof(marker), "inventory-live-mark-%ld-%d", (long)getpid(),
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
            if (!bot_tick(bot)) {
                snprintf(error, error_size, "%s: disconnected (%s)", command,
                    bot->disconnect_reason);
                return false;
            }
        }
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
        if (!bot_ticks(bot, 5)) return false;
    }
    return false;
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
    bot->spawned = false;
    bot->disconnected = false;
    bot->disconnect_reason[0] = '\0';
    bot->positions = 0U;
    bot->sequence = 0;
    if (mc_session_connect(bot->session, bot->host, bot->port, bot->user, error,
            error_size) != 0) {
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
    if (mc_client_send_client_information(mc_session_client(bot->session),
            &information, error, error_size) != 0) {
        return false;
    }
    bot->next_tick = now_ms();
    const int64_t deadline = now_ms() + 60000;
    for (;;) {
        if (bot->spawned && bot->positions > 0U) {
            McPlayerState state;
            mc_local_player_state(mc_session_player(bot->session), &state);
            if (mc_world_get_block(mc_session_world(bot->session), floor_int(state.x),
                    floor_int(state.y), floor_int(state.z)) >= 0) {
                break;
            }
        }
        if (now_ms() > deadline) {
            snprintf(error, error_size, "no spawn within 60 s");
            return false;
        }
        if (!bot_tick(bot)) {
            snprintf(error, error_size, "disconnected while joining: %s",
                bot->disconnect_reason);
            return false;
        }
    }
    return bot_ticks(bot, 20);
}

/* tp, then waits until the client is there with the chunks around loaded */
static bool bot_teleport(Bot *bot, double x, double y, double z, float yaw, float pitch,
    char *error, size_t error_size)
{
    char xs[40], ys[40], zs[40], yaws[40], pitches[40], command[256];
    fmt_double(xs, sizeof(xs), x);
    fmt_double(ys, sizeof(ys), y);
    fmt_double(zs, sizeof(zs), z);
    fmt_float(yaws, sizeof(yaws), yaw);
    fmt_float(pitches, sizeof(pitches), pitch);
    snprintf(command, sizeof(command), "tp %s %s %s %s %s %s", bot->user, xs, ys, zs, yaws,
        pitches);
    if (!bot_command(bot, command, error, error_size)) return false;
    const McWorld *world = mc_session_world(bot->session);
    const int64_t deadline = now_ms() + 60000;
    for (;;) {
        McPlayerState state;
        mc_local_player_state(mc_session_player(bot->session), &state);
        bool loaded = fabs(state.x - x) < 0.01 && fabs(state.z - z) < 0.01;
        for (int32_t dx = -32; loaded && dx <= 32; dx += 16) {
            for (int32_t dz = -32; loaded && dz <= 32; dz += 16) {
                if (mc_world_get_block(world, floor_int(x) + dx, -64, floor_int(z) + dz) < 0) {
                    loaded = false;
                }
            }
        }
        if (loaded) return true;
        if (now_ms() > deadline) {
            snprintf(error, error_size, "%s: the client did not get there", command);
            return false;
        }
        if (!bot_tick(bot)) {
            snprintf(error, error_size, "%s: disconnected (%s)", command, bot->disconnect_reason);
            return false;
        }
    }
}

/* idles until no inventory packet arrived for LIVE_SETTLE_QUIET ticks */
static bool bot_settle(Bot *bot)
{
    for (int i = 0; i < LIVE_SETTLE_MAX; i++) {
        if (!bot_tick(bot)) return false;
        if (i >= LIVE_SETTLE_MIN && bot->ticks - bot->last_inventory_packet >= LIVE_SETTLE_QUIET) {
            return true;
        }
    }
    return true;
}

static const char *const RESET_COMMANDS[] = {
    "gamemode survival %s", "effect clear %s", "clear %s", "xp set %s 0 levels",
    "xp set %s 0 points", "kill @e[type=!minecraft:player]", "weather clear 1000000",
    "time set 1000",
};

static bool bot_reset(Bot *bot, char *error, size_t error_size)
{
    McError mc_error;
    McMenuInfo menu;
    mc_inventory_menu(bot->inv, &menu);
    if (menu.container_id != 0) {
        (void)mc_inventory_close(bot->inv, bot_sink, bot, &mc_error);
        pkts_clear(&bot->sent);
    }
    bot->hold_use = false;
    bot->sneak = false;
    bot->fixed_rotation = false;
    for (size_t i = 0; i < sizeof(RESET_COMMANDS) / sizeof(RESET_COMMANDS[0]); i++) {
        char command[256];
        if (strstr(RESET_COMMANDS[i], "%s") != NULL) {
            snprintf(command, sizeof(command), "%.*s%s%s",
                (int)(strstr(RESET_COMMANDS[i], "%s") - RESET_COMMANDS[i]), RESET_COMMANDS[i],
                bot->user, strstr(RESET_COMMANDS[i], "%s") + 2);
        } else {
            snprintf(command, sizeof(command), "%s", RESET_COMMANDS[i]);
        }
        char ignored[512];
        /* "No entity was found" and the like are fine here */
        if (!bot_command(bot, command, ignored, sizeof(ignored)) && bot->disconnected) {
            snprintf(error, error_size, "%s", ignored);
            return false;
        }
    }
    return true;
}

static bool bot_select(Bot *bot, int32_t slot)
{
    McError error;
    if (mc_inventory_selected_slot(bot->inv) == slot) return true;
    if (!mc_inventory_select_hotbar(bot->inv, slot, &error)) return false;
    return bot_ticks(bot, 2);
}

/* ---------------------------------------------------------------- inventory run */

typedef struct {
    const char *status;         /* PASS FAIL ERROR */
    size_t actions, actions_ok;
    size_t sends_same;
    size_t states_total, states_same;
    unsigned server_updates, corrections;
    size_t offhand_total, offhand_ok;
    long final_diff;            /* -1: not compared */
    size_t start_diff;
    int log_warnings;
    char menus[64];
    char note[1024];
    StrList details;
} Result;

static void result_fail(Result *r, const char *status, const char *format, ...)
    LIVE_PRINTF(3, 4);

static void result_fail(Result *r, const char *status, const char *format, ...)
{
    if (strcmp(r->status, "ERROR") != 0) r->status = status;
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    appendf(r->note, sizeof(r->note), "%s%s", r->note[0] != '\0' ? "; " : "", text);
}

static const char *MENU_NAMES[] = {
    "generic_9x1", "generic_9x2", "generic_9x3", "generic_9x4", "generic_9x5", "generic_9x6",
    "generic_3x3", "crafter_3x3", "anvil", "beacon", "blast_furnace", "brewing_stand",
    "crafting", "enchantment", "furnace", "grindstone", "hopper", "lectern", "loom",
    "merchant", "shulker_box", "smithing", "smoker", "cartography_table", "stonecutter",
};

static const char *menu_name(int32_t type)
{
    if (type == MC_MENU_INVENTORY) return "inventory";
    if (type == MC_MENU_HORSE) return "horse";
    if (type == MC_MENU_NAUTILUS) return "nautilus";
    if (type >= 0 && (size_t)type < sizeof(MENU_NAMES) / sizeof(MENU_NAMES[0])) {
        return MENU_NAMES[type];
    }
    return "?";
}

static void note_menu(Result *r, int32_t type)
{
    const char *name = menu_name(type);
    if (selected(r->menus, name)) return;
    appendf(r->menus, sizeof(r->menus), "%s%s", r->menus[0] != '\0' ? "," : "", name);
}

/* compares the live state with recorded expectations; returns mismatches */
static size_t compare_expects(Bot *bot, const ExpectList *list, char *first, size_t size)
{
    McMenuInfo menu;
    mc_inventory_menu(bot->inv, &menu);
    size_t mismatches = 0U;
    if (first != NULL && size > 0U) first[0] = '\0';
    for (size_t i = 0; i < list->count; i++) {
        const Expect *e = &list->items[i];
        bool same = true;
        char what[160] = "";
        char live_text[64] = "", rec_text[64] = "";
        switch (e->kind) {
        case EXP_MENU:
            same = (e->container == 0) == (menu.container_id == 0) && e->menu_type == menu.menu_type;
            snprintf(what, sizeof(what), "menu %s, recorded %s", menu_name(menu.menu_type),
                menu_name(e->menu_type));
            break;
        case EXP_SLOT: {
            const int32_t container = e->container == 0 ? 0 : menu.container_id;
            const McItemStack *live = e->container != 0 && menu.container_id == 0
                ? NULL : mc_inventory_slot(bot->inv, container, e->slot);
            same = rec_stack_equals(&e->stack, live);
            stack_text(live, live_text, sizeof(live_text));
            rec_stack_text(&e->stack, rec_text, sizeof(rec_text));
            snprintf(what, sizeof(what), "%s slot %d: %s, recorded %s",
                e->container == 0 ? "inventory menu" : "menu", (int)e->slot, live_text, rec_text);
            break;
        }
        case EXP_CARRIED:
            same = rec_stack_equals(&e->stack, mc_inventory_carried(bot->inv));
            stack_text(mc_inventory_carried(bot->inv), live_text, sizeof(live_text));
            rec_stack_text(&e->stack, rec_text, sizeof(rec_text));
            snprintf(what, sizeof(what), "carried %s, recorded %s", live_text, rec_text);
            break;
        case EXP_SELECTED:
            same = mc_inventory_selected_slot(bot->inv) == e->slot;
            snprintf(what, sizeof(what), "selected %d, recorded %d",
                (int)mc_inventory_selected_slot(bot->inv), (int)e->slot);
            break;
        case EXP_ITEM:
            same = rec_stack_equals(&e->stack, mc_inventory_item(bot->inv, e->slot));
            stack_text(mc_inventory_item(bot->inv, e->slot), live_text, sizeof(live_text));
            rec_stack_text(&e->stack, rec_text, sizeof(rec_text));
            snprintf(what, sizeof(what), "item %d %s, recorded %s", (int)e->slot, live_text,
                rec_text);
            break;
        }
        if (!same) {
            const McItemStack *live = NULL;
            if (e->kind == EXP_CARRIED) live = mc_inventory_carried(bot->inv);
            else if (e->kind == EXP_ITEM) live = mc_inventory_item(bot->inv, e->slot);
            else if (e->kind == EXP_SLOT && !(e->container != 0 && menu.container_id == 0)) {
                live = mc_inventory_slot(bot->inv, e->container == 0 ? 0 : menu.container_id,
                    e->slot);
            }
            if (e->kind != EXP_MENU && e->kind != EXP_SELECTED
                && rec_stack_patch_only(&e->stack, live)) {
                appendf(what, sizeof(what), " (other components)");
            }
            if (mismatches == 0U && first != NULL) snprintf(first, size, "%s", what);
            mismatches++;
        }
    }
    return mismatches;
}

/* use_item_on with the recorded hit and the bot's next prediction sequence
 * (MultiPlayerGameMode.startPrediction) */
static bool send_use_item_on(Bot *bot, const Step *step, Result *r)
{
    McReader reader;
    mc_reader_init(&reader, step->payload, step->payload_size);
    int32_t hand = 0, direction = 0, sequence = 0;
    int64_t position = 0;
    float x = 0.0F, y = 0.0F, z = 0.0F;
    bool inside = false, border = false;
    if (!mc_reader_varint(&reader, &hand) || !mc_reader_i64(&reader, &position)
        || !mc_reader_varint(&reader, &direction) || !mc_reader_float(&reader, &x)
        || !mc_reader_float(&reader, &y) || !mc_reader_float(&reader, &z)
        || !mc_reader_bool(&reader, &inside) || !mc_reader_bool(&reader, &border)
        || !mc_reader_varint(&reader, &sequence)) {
        result_fail(r, "ERROR", "bad recorded use_item_on");
        return false;
    }
    unsigned char storage[64];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    bot->sequence++;
    mc_packet_varint(&packet, hand);
    mc_packet_i64(&packet, position);
    mc_packet_varint(&packet, direction);
    mc_packet_float(&packet, x);
    mc_packet_float(&packet, y);
    mc_packet_float(&packet, z);
    mc_packet_bool(&packet, inside);
    mc_packet_bool(&packet, border);
    mc_packet_varint(&packet, bot->sequence);
    mc_world_set_prediction_sequence(mc_session_world(bot->session), bot->sequence);
    char error[256] = "";
    if (packet.failed || mc_client_send(mc_session_client(bot->session), SB_USE_ITEM_ON,
            packet.data, packet.length, error, sizeof(error)) != 0) {
        result_fail(r, "ERROR", "use_item_on: %s", error);
        return false;
    }
    return true;
}

/* interact on the entity the scenario summoned, with the recorded hand,
 * hit location and sneak flag */
static bool send_interact(Bot *bot, const Step *step, Result *r)
{
    McReader reader;
    mc_reader_init(&reader, step->payload, step->payload_size);
    int32_t recorded = 0;
    if (!mc_reader_varint(&reader, &recorded)) {
        result_fail(r, "ERROR", "bad recorded interact");
        return false;
    }
    McPlayerState state;
    mc_local_player_state(mc_session_player(bot->session), &state);
    const Entity *target = NULL;
    double best = 36.0;
    for (size_t i = 0; i < bot->entity_count; i++) {
        const Entity *e = &bot->entities[i];
        const double dx = e->x - state.x, dy = e->y - state.y, dz = e->z - state.z;
        const double distance = dx * dx + dy * dy + dz * dz;
        if (e->id != bot->entity_id && distance < best) {
            best = distance;
            target = e;
        }
    }
    if (target == NULL) {
        result_fail(r, "ERROR", "no entity to interact with");
        return false;
    }
    unsigned char storage[64];
    McPacket packet;
    mc_packet_init(&packet, storage, sizeof(storage));
    mc_packet_varint(&packet, target->id);
    mc_packet_bytes(&packet, step->payload + (step->payload_size - mc_reader_remaining(&reader)),
        mc_reader_remaining(&reader));
    char error[256] = "";
    if (packet.failed || mc_client_send(mc_session_client(bot->session), SB_INTERACT,
            packet.data, packet.length, error, sizeof(error)) != 0) {
        result_fail(r, "ERROR", "interact: %s", error);
        return false;
    }
    return true;
}

/* a pending check of the swap-offhand key: main hand and offhand swapped
 * once the server answered */
typedef struct {
    bool active;
    McItemStack main_before, off_before;
    size_t action;
} OffhandCheck;

static void offhand_finish(Bot *bot, OffhandCheck *check, Result *r)
{
    if (!check->active) return;
    check->active = false;
    const int32_t selected_slot = mc_inventory_selected_slot(bot->inv);
    const bool ok = stack_same(mc_inventory_item(bot->inv, selected_slot), &check->off_before)
        && stack_same(mc_inventory_item(bot->inv, MC_INVENTORY_SLOT_OFFHAND), &check->main_before);
    r->offhand_total++;
    if (ok) r->offhand_ok++;
    else result_fail(r, "FAIL", "swap_offhand (action %zu): hands not swapped", check->action);
    mc_item_stack_clear(&check->main_before);
    mc_item_stack_clear(&check->off_before);
}

static bool decode_rename(const char *hex, char *out, size_t size)
{
    unsigned char *bytes = NULL;
    size_t length = 0U;
    if (!parse_hex(hex, &bytes, &length) || length + 1U > size) {
        free(bytes);
        return false;
    }
    if (length > 0U) memcpy(out, bytes, length);
    out[length] = '\0';
    free(bytes);
    return true;
}

static void perform_action(Bot *bot, const Step *step, OffhandCheck *offhand, Result *r)
{
    char text[4096];
    snprintf(text, sizeof(text), "%s", step->text);
    char *w[16];
    const size_t n = split_words(text, w, 16);
    McInventory *inv = bot->inv;
    McMenuInfo menu;
    mc_inventory_menu(inv, &menu);
    McError error;
    mc_error_clear(&error);
    pkts_clear(&bot->sent);
    offhand_finish(bot, offhand, r);
    int32_t a = 0, b = 0, c = 0, d = 0;
    bool ok = false, parsed = true;
    /* recorded container ids map to the live ones */
    const int32_t live_container = n >= 2U && parse_int(w[1], &a) && a != 0 ? menu.container_id : 0;
    bool swap_check = false;
    McItemStack swap_slot, swap_off;
    mc_item_stack_init(&swap_slot);
    mc_item_stack_init(&swap_off);
    if (strcmp(w[0], "click") == 0 && n == 5U) {
        parsed = parse_int(w[2], &b) && parse_int(w[3], &c) && parse_int(w[4], &d);
        if (parsed && d == MC_CONTAINER_INPUT_SWAP && c == MC_SWAP_BUTTON_OFFHAND
            && !(live_container == 0 && b == MC_INVENTORY_MENU_SLOT_OFFHAND)) {
            swap_check = true;
            stack_copy(&swap_slot, mc_inventory_slot(inv, live_container, b));
            stack_copy(&swap_off, mc_inventory_item(inv, MC_INVENTORY_SLOT_OFFHAND));
        }
        if (parsed) ok = mc_inventory_click(inv, live_container, b, c, d, bot_sink, bot, &error);
    } else if (strcmp(w[0], "button") == 0 && n == 3U) {
        parsed = parse_int(w[2], &b);
        if (parsed) ok = mc_inventory_click_button(inv, live_container, b, bot_sink, bot, &error);
    } else if (strcmp(w[0], "close") == 0 && n == 1U) {
        ok = mc_inventory_close(inv, bot_sink, bot, &error);
    } else if (strcmp(w[0], "trade") == 0 && n == 2U) {
        ok = mc_inventory_select_trade(inv, a, bot_sink, bot, &error);
    } else if (strcmp(w[0], "rename") == 0 && n == 2U) {
        char name[512];
        parsed = decode_rename(w[1], name, sizeof(name));
        if (parsed) ok = mc_inventory_rename_item(inv, name, bot_sink, bot, &error);
    } else if (strcmp(w[0], "beacon") == 0 && n == 3U) {
        parsed = parse_int(w[2], &b);
        if (parsed) ok = mc_inventory_set_beacon(inv, a, b, bot_sink, bot, &error);
    } else if (strcmp(w[0], "slot_state") == 0 && n == 3U) {
        parsed = parse_int(w[2], &b);
        if (parsed) ok = mc_inventory_set_slot_state(inv, a, b != 0, bot_sink, bot, &error);
    } else if (strcmp(w[0], "hotbar") == 0 && n == 2U) {
        ok = mc_inventory_select_hotbar(inv, a, &error);
    } else if (strcmp(w[0], "swap_offhand") == 0 && n == 1U) {
        offhand->active = true;
        offhand->action = bot->action_index;
        mc_item_stack_init(&offhand->main_before);
        mc_item_stack_init(&offhand->off_before);
        stack_copy(&offhand->main_before, mc_inventory_item(inv, mc_inventory_selected_slot(inv)));
        stack_copy(&offhand->off_before, mc_inventory_item(inv, MC_INVENTORY_SLOT_OFFHAND));
        ok = mc_inventory_swap_offhand(inv, bot_sink, bot, &error);
    } else if (strcmp(w[0], "drop") == 0 && n == 2U) {
        ok = mc_inventory_drop(inv, a != 0, bot_sink, bot, &error);
    } else if (strcmp(w[0], "use") == 0 && n == 1U) {
        ok = mc_inventory_use_item(inv, bot_sink, bot, &error);
        /* Minecraft.handleKeybinds: the key stays down while the item is in use */
        bot->hold_use = step->hold_use;
    } else if (strcmp(w[0], "release") == 0 && n == 1U) {
        ok = mc_inventory_release_use_item(inv, bot_sink, bot, &error);
        bot->hold_use = false;
    } else if (strcmp(w[0], "pick_block") == 0 && n == 5U) {
        parsed = parse_int(w[2], &b) && parse_int(w[3], &c) && parse_int(w[4], &d);
        if (parsed) ok = mc_inventory_pick_block(inv, a, b, c, d != 0, bot_sink, bot, &error);
    } else if (strcmp(w[0], "pick_entity") == 0 && n == 3U) {
        parsed = parse_int(w[2], &b);
        if (parsed) ok = mc_inventory_pick_entity(inv, a, b != 0, bot_sink, bot, &error);
    } else if (strcmp(w[0], "creative") == 0 && n == 5U) {
        RecStack rec;
        parsed = rec_stack_parse(w + 2, &rec);
        if (parsed) {
            McItemStack stack;
            mc_item_stack_init(&stack);
            if (rec.item != 0 && rec.count > 0) {
                parsed = mc_item_stack_set(&stack, rec.item, rec.count, rec.patch,
                    rec.patch_size, &error);
            }
            if (parsed) ok = mc_inventory_creative_set_slot(inv, a, &stack, bot_sink, bot, &error);
            mc_item_stack_clear(&stack);
            rec_stack_free(&rec);
        }
    } else {
        parsed = false;
    }
    if (!parsed) {
        result_fail(r, "ERROR", "cannot run action \"%s\"", step->text);
        mc_item_stack_clear(&swap_slot);
        mc_item_stack_clear(&swap_off);
        return;
    }
    r->actions++;
    if ((ok ? 1 : 0) == step->expected_result) {
        r->actions_ok++;
    } else {
        result_fail(r, "FAIL", "action %zu \"%s\" returned %d (%s), recorded %d",
            bot->action_index, step->text, ok ? 1 : 0, mc_error_name(error.code),
            step->expected_result);
    }
    /* the packets it sent, against the real client's */
    bool sends_same = bot->sent.count == step->sends.count;
    for (size_t i = 0; sends_same && i < bot->sent.count; i++) {
        sends_same = sent_equal(&bot->sent.items[i], &step->sends.items[i]);
    }
    if (sends_same) r->sends_same++;
    else {
        strlist_addf(&r->details, "action %zu \"%s\": sent %zu packets, the real client %zu "
            "(or other bytes)", bot->action_index, step->text, bot->sent.count,
            step->sends.count);
    }
    /* the state right after it, against the real client's */
    if (step->expects.count > 0U) {
        char first[256];
        const size_t mismatches = compare_expects(bot, &step->expects, first, sizeof(first));
        r->states_total++;
        if (mismatches == 0U) r->states_same++;
        else {
            strlist_addf(&r->details, "action %zu \"%s\": %zu values differ from the real "
                "client, first: %s", bot->action_index, step->text, mismatches, first);
        }
    }
    if (swap_check) {
        const bool swapped = stack_same(mc_inventory_slot(inv, live_container, b), &swap_off)
            && stack_same(mc_inventory_item(inv, MC_INVENTORY_SLOT_OFFHAND), &swap_slot);
        r->offhand_total++;
        if (swapped) r->offhand_ok++;
        else result_fail(r, "FAIL", "SWAP 40 on slot %d did not swap with the offhand", (int)b);
    }
    mc_item_stack_clear(&swap_slot);
    mc_item_stack_clear(&swap_off);
    McMenuInfo after;
    mc_inventory_menu(inv, &after);
    note_menu(r, after.menu_type);
}

/* the client's container 0 at begin against the recording's */
static size_t compare_start(Bot *bot, const Scenario *s)
{
    if (s->start_content == NULL) return 0U;
    McReader reader;
    mc_reader_init(&reader, s->start_content, s->start_content_size);
    int32_t container = 0, state = 0, count = 0;
    if (!mc_reader_varint(&reader, &container) || !mc_reader_varint(&reader, &state)
        || !mc_reader_varint(&reader, &count)) {
        return 1U;
    }
    size_t differ = 0U;
    McError error;
    for (int32_t i = 0; i < count; i++) {
        McItemStack stack;
        mc_item_stack_init(&stack);
        if (!mc_item_stack_read(&stack, &reader, &error)) return differ + 1U;
        if (!stack_same(&stack, mc_inventory_slot(bot->inv, 0, i))) differ++;
        mc_item_stack_clear(&stack);
    }
    return differ;
}

static int count_log_warnings(const Bot *bot, StrList *details)
{
    int count = 0;
    const char *line = bot->log;
    while (line != NULL && *line != '\0') {
        const char *eol = strchr(line, '\n');
        const size_t length = eol != NULL ? (size_t)(eol - line) : strlen(line);
        char text[512];
        snprintf(text, sizeof(text), "%.*s", (int)(length < 500U ? length : 500U), line);
        if (strstr(text, "WARN]") != NULL && strstr(text, "Can't keep up") == NULL) {
            count++;
            if (count <= 2) strlist_addf(details, "server log: %s", text);
        }
        line = eol != NULL ? eol + 1 : NULL;
    }
    return count;
}

static void run_inventory(Bot *bot, Scenario *s, Result *r)
{
    char error[1024] = "";
    r->status = "PASS";
    r->final_diff = -1;
    if (!bot_reset(bot, error, sizeof(error))) {
        result_fail(r, "ERROR", "reset: %s", error);
        return;
    }
    if (!bot_teleport(bot, s->x, s->y, s->z, s->yaw, s->pitch, error, sizeof(error))) {
        result_fail(r, "ERROR", "%s", error);
        return;
    }
    bot->fixed_rotation = true;
    bot->yaw = s->yaw;
    bot->pitch = s->pitch;
    /* the scenario's spot: empty, flat ground (a re-run on a kept server) */
    const int32_t ox = floor_int(s->x), oz = floor_int(s->z);
    char command[512];
    snprintf(command, sizeof(command), "fill %d -60 %d %d -54 %d air", (int)(ox - 6), (int)(oz - 6),
        (int)(ox + 6), (int)(oz + 6));
    if (!bot_command(bot, command, error, sizeof(error))) {
        result_fail(r, "ERROR", "%s", error);
        return;
    }
    snprintf(command, sizeof(command), "fill %d -61 %d %d -61 %d grass_block", (int)(ox - 6),
        (int)(oz - 6), (int)(ox + 6), (int)(oz + 6));
    if (!bot_command(bot, command, error, sizeof(error))) {
        result_fail(r, "ERROR", "%s", error);
        return;
    }
    bot->entity_count = 0U;
    for (size_t i = 0; i < s->console.count; i++) {
        if (!bot_command(bot, s->console.items[i], error, sizeof(error))) {
            result_fail(r, "ERROR", "setup: %s", error);
            return;
        }
    }
    if (!bot_select(bot, s->held)) {
        result_fail(r, "ERROR", "cannot select hotbar slot %d", (int)s->held);
        return;
    }
    if (s->prep_use_item) {
        /* setup, not under test: MEDIUM refuses EmptyMapItem.use (the map
         * it makes is the server's), so the bot sends use_item itself */
        unsigned char storage[32];
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        bot->sequence++;
        mc_packet_varint(&packet, 0);                       /* MAIN_HAND */
        mc_packet_varint(&packet, bot->sequence);
        mc_packet_float(&packet, s->yaw);
        mc_packet_float(&packet, s->pitch);
        mc_world_set_prediction_sequence(mc_session_world(bot->session), bot->sequence);
        if (!bot_ticks(bot, 10) || packet.failed
            || mc_client_send(mc_session_client(bot->session), SB_USE_ITEM, packet.data,
                packet.length, error, sizeof(error)) != 0) {
            result_fail(r, "ERROR", "preparation: use_item failed %s", error);
            return;
        }
        if (!bot_ticks(bot, 30)) {
            result_fail(r, "ERROR", "preparation: %s", bot->disconnect_reason);
            return;
        }
    }
    if (!bot_settle(bot)) {
        result_fail(r, "ERROR", "setup: %s", bot->disconnect_reason);
        return;
    }
    const McWorld *world = mc_session_world(bot->session);
    for (size_t i = 0; i < s->block_count; i++) {
        const Block *b = &s->blocks[i];
        const int32_t state = mc_world_get_block(world, b->x, b->y, b->z);
        if (state != b->state) {
            result_fail(r, "ERROR", "setup: block %d %d %d is %d, recorded %d", (int)b->x,
                (int)b->y, (int)b->z, (int)state, (int)b->state);
            return;
        }
    }
    r->start_diff = compare_start(bot, s);
    McMenuInfo menu;
    mc_inventory_menu(bot->inv, &menu);
    note_menu(r, menu.menu_type);

    /* run the recording */
    log_reset(bot);
    bot->scenario = s;
    bot->action_index = 0U;
    bot->pending_open = -1;
    bot->server_updates = 0U;
    bot->corrections = 0U;
    strlist_clear(&bot->details);
    snapshot_take(bot);
    OffhandCheck offhand;
    memset(&offhand, 0, sizeof(offhand));
    for (size_t i = 0; i < s->step_count && !bot->disconnected; i++) {
        const Step *step = &s->steps[i];
        switch (step->kind) {
        case STEP_TICK:
            (void)bot_tick(bot);
            break;
        case STEP_USE_BLOCK:
            (void)send_use_item_on(bot, step, r);
            break;
        case STEP_USE_ENTITY:
            (void)send_interact(bot, step, r);
            break;
        case STEP_SERVER:
            if (!console_write(bot, step->text)) result_fail(r, "ERROR", "console write failed");
            break;
        case STEP_SNEAK:
            /* the interact that opens a mount's inventory carries the
             * sneak (usingSecondaryAction); player_input carries it too,
             * and its release when the screen opens */
            bot->sneak = step->sneak_down;
            break;
        case STEP_INJECT: {
            McError mc_error;
            if (!mc_inventory_apply_packet(bot->inv, step->packet_id, step->payload,
                    step->payload_size, &mc_error)) {
                result_fail(r, "ERROR", "injected packet %d refused (error %d)",
                    (int)step->packet_id, (int)mc_error.code);
            }
            McMenuInfo injected;
            mc_inventory_menu(bot->inv, &injected);
            note_menu(r, injected.menu_type);
            break;
        }
        case STEP_ACTION:
            bot->action_index++;
            perform_action(bot, step, &offhand, r);
            snapshot_take(bot);
            break;
        }
    }
    for (int i = 0; i < LIVE_POST_TICKS && !bot->disconnected; i++) (void)bot_tick(bot);
    offhand_finish(bot, &offhand, r);
    bot->scenario = NULL;
    bot->hold_use = false;
    r->server_updates = bot->server_updates;
    r->corrections = bot->corrections;
    for (size_t i = 0; i < bot->details.count; i++) strlist_add(&r->details, bot->details.items[i]);
    if (bot->corrections > 0U) {
        result_fail(r, "FAIL", "%u correction%s from the server", bot->corrections,
            bot->corrections == 1U ? "" : "s");
    }
    if (bot->disconnected) result_fail(r, "FAIL", "kicked: %s", bot->disconnect_reason);
    if (s->final.count > 0U) {
        char first[256];
        r->final_diff = (long)compare_expects(bot, &s->final, first, sizeof(first));
        if (r->final_diff > 0) {
            strlist_addf(&r->details, "final state: %ld values differ from the real client, "
                "first: %s", r->final_diff, first);
        }
    }
    r->log_warnings = count_log_warnings(bot, &r->details);
}

/* ---------------------------------------------------------------- light run */

typedef struct {
    const char *name;
    int32_t dx, dz;             /* torch offset from the spot origin */
    bool roof;
} LightCase;

static const LightCase LIGHT_CASES[] = {
    {"light_torch_mid", 8, 8, false},
    {"light_torch_chunk_border", 15, 6, false},
    {"light_torch_under_roof", 8, 8, true},
};

typedef struct {
    const char *name;
    char change[64];
    size_t compared, skipped;
    size_t sky_diff, block_diff;
    int client_sky, client_block, server_sky, server_block;   /* at the torch */
    const char *status;
    char note[512];
} LightResult;

static bool observer_connect(Bot *bot, Observer *o, char *error, size_t error_size)
{
    McCallbacks callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_packet = observer_on_packet;
    o->client = mc_client_create(MC_MEDIUM_PROTOCOL, &callbacks, o, error, error_size);
    if (o->client == NULL) return false;
    if (mc_client_connect(o->client, bot->host, bot->port, o->user, error, error_size) != 0) {
        mc_client_destroy(o->client);
        o->client = NULL;
        return false;
    }
    bot->observer = o;
    char command[256];
    snprintf(command, sizeof(command), "tp %s 0.5 -60 %d.5", o->user, LIGHT_PARK_Z);
    return bot_command(bot, command, error, error_size) && bot_ticks(bot, 20);
}

/* Teleports the observer next to the torch and reads the light the server
 * sends there; compares it with the bot's mc_world_light. */
static void light_compare(Bot *bot, Observer *o, int32_t tx, int32_t ty, int32_t tz,
    LightResult *row)
{
    char error[512] = "";
    row->status = "PASS";
    const int32_t cx0 = (tx - LIGHT_RADIUS) >> 4, cx1 = (tx + LIGHT_RADIUS) >> 4;
    const int32_t cz0 = (tz - LIGHT_RADIUS) >> 4, cz1 = (tz + LIGHT_RADIUS) >> 4;
    /* the client's light first (the bot ticked since the change) */
    static int client_sky[2 * LIGHT_RADIUS + 1][LIGHT_MAX_Y - LIGHT_MIN_Y + 1][2 * LIGHT_RADIUS + 1];
    static int client_block[2 * LIGHT_RADIUS + 1][LIGHT_MAX_Y - LIGHT_MIN_Y + 1][2 * LIGHT_RADIUS + 1];
    const McWorld *world = mc_session_world(bot->session);
    for (int32_t dx = -LIGHT_RADIUS; dx <= LIGHT_RADIUS; dx++) {
        for (int32_t y = LIGHT_MIN_Y; y <= LIGHT_MAX_Y; y++) {
            for (int32_t dz = -LIGHT_RADIUS; dz <= LIGHT_RADIUS; dz++) {
                int32_t sky = -1, block = -1;
                if (!mc_world_light(world, tx + dx, y, tz + dz, &sky, &block)) sky = block = -1;
                client_sky[dx + LIGHT_RADIUS][y - LIGHT_MIN_Y][dz + LIGHT_RADIUS] = (int)sky;
                client_block[dx + LIGHT_RADIUS][y - LIGHT_MIN_Y][dz + LIGHT_RADIUS] = (int)block;
            }
        }
    }
    /* the observer must have forgotten these chunks, then gets them fresh */
    const int64_t forget_deadline = now_ms() + 30000;
    for (;;) {
        bool any = false;
        for (int32_t cx = cx0; cx <= cx1; cx++) {
            for (int32_t cz = cz0; cz <= cz1; cz++) {
                const ObsChunk *chunk = observer_chunk(o, cx, cz, false);
                if (chunk != NULL && chunk->loaded) any = true;
            }
        }
        if (!any) break;
        if (now_ms() > forget_deadline || !bot_tick(bot)) {
            row->status = "ERROR";
            snprintf(row->note, sizeof(row->note), "observer kept the chunks loaded");
            return;
        }
    }
    const uint64_t serial = o->serial;
    char command[256];
    snprintf(command, sizeof(command), "tp %s %d.5 -60 %d.5", o->user, (int)tx, (int)tz);
    if (!bot_command(bot, command, error, sizeof(error))) {
        row->status = "ERROR";
        snprintf(row->note, sizeof(row->note), "%s", error);
        return;
    }
    const int64_t deadline = now_ms() + 30000;
    for (;;) {
        bool all = true;
        for (int32_t cx = cx0; cx <= cx1; cx++) {
            for (int32_t cz = cz0; cz <= cz1; cz++) {
                const ObsChunk *chunk = observer_chunk(o, cx, cz, false);
                if (chunk == NULL || !chunk->loaded || chunk->serial <= serial) all = false;
            }
        }
        if (all) break;
        if (o->failed || now_ms() > deadline || !bot_tick(bot)) {
            row->status = "ERROR";
            snprintf(row->note, sizeof(row->note), "observer got no chunks (%s)",
                o->failed ? o->reason : "timeout");
            return;
        }
    }
    for (int32_t cx = cx0; cx <= cx1 && strcmp(row->status, "PASS") == 0; cx++) {
        for (int32_t cz = cz0; cz <= cz1; cz++) {
            const ObsChunk *chunk = observer_chunk(o, cx, cz, false);
            ChunkLight light;
            if (chunk == NULL || !chunk_light_parse(chunk, &light, error, sizeof(error))) {
                row->status = "ERROR";
                snprintf(row->note, sizeof(row->note), "%s", error);
                break;
            }
            for (int32_t x = cx * 16; x < cx * 16 + 16; x++) {
                if (x < tx - LIGHT_RADIUS || x > tx + LIGHT_RADIUS) continue;
                for (int32_t z = cz * 16; z < cz * 16 + 16; z++) {
                    if (z < tz - LIGHT_RADIUS || z > tz + LIGHT_RADIUS) continue;
                    for (int32_t y = LIGHT_MIN_Y; y <= LIGHT_MAX_Y; y++) {
                        const int csky = client_sky[x - tx + LIGHT_RADIUS][y - LIGHT_MIN_Y][z - tz + LIGHT_RADIUS];
                        const int cblock = client_block[x - tx + LIGHT_RADIUS][y - LIGHT_MIN_Y][z - tz + LIGHT_RADIUS];
                        const int ssky = chunk_light_value(&light, true, x, y, z);
                        const int sblock = chunk_light_value(&light, false, x, y, z);
                        if (x == tx && y == ty && z == tz) {
                            row->client_sky = csky;
                            row->client_block = cblock;
                            row->server_sky = ssky;
                            row->server_block = sblock;
                        }
                        if (ssky < 0) {
                            row->skipped++;
                        } else {
                            row->compared++;
                            if (ssky != csky) {
                                if (row->sky_diff == 0U) {
                                    appendf(row->note, sizeof(row->note), "sky at %d %d %d: "
                                        "client %d, server %d; ", (int)x, (int)y, (int)z, csky, ssky);
                                }
                                row->sky_diff++;
                            }
                        }
                        row->compared++;
                        if (sblock != cblock) {
                            if (row->block_diff == 0U) {
                                appendf(row->note, sizeof(row->note), "block at %d %d %d: "
                                    "client %d, server %d; ", (int)x, (int)y, (int)z, cblock, sblock);
                            }
                            row->block_diff++;
                        }
                    }
                }
            }
        }
    }
    if (strcmp(row->status, "PASS") == 0 && (row->sky_diff > 0U || row->block_diff > 0U)) {
        row->status = "FAIL";
    }
    /* park the observer so the next comparison gets the chunks fresh */
    snprintf(command, sizeof(command), "tp %s 0.5 -60 %d.5", o->user, LIGHT_PARK_Z);
    if (!bot_command(bot, command, error, sizeof(error))) {
        row->status = "ERROR";
        appendf(row->note, sizeof(row->note), "park: %s", error);
    }
}

/* waits until the client's world shows the change at x y z */
static bool wait_block(Bot *bot, int32_t x, int32_t y, int32_t z, bool want_air)
{
    const McWorld *world = mc_session_world(bot->session);
    for (int i = 0; i < 100; i++) {
        const int32_t state = mc_world_get_block(world, x, y, z);
        if (state >= 0 && (state == 0) == want_air) return bot_ticks(bot, 10);
        if (!bot_tick(bot)) return false;
    }
    return false;
}

static size_t run_light_case(Bot *bot, Observer *o, size_t index, LightResult *rows,
    size_t capacity)
{
    const LightCase *lc = &LIGHT_CASES[index];
    const int32_t tx = LIGHT_ORIGIN_X + LIGHT_SPACING * (int32_t)index + lc->dx;
    const int32_t ty = -60;
    const int32_t tz = lc->dz;
    size_t count = 0U;
    char error[1024] = "";
    LightResult *row = &rows[count];
    memset(row, 0, sizeof(*row));
    row->name = lc->name;
    row->status = "ERROR";
    snprintf(row->change, sizeof(row->change), "setup");
    if (!bot_reset(bot, error, sizeof(error))
        || !bot_teleport(bot, tx + 0.5, -60.0, tz - 2.5, 0.0F, 45.0F, error, sizeof(error))) {
        snprintf(row->note, sizeof(row->note), "%s", error);
        return 1U;
    }
    bot->fixed_rotation = true;
    bot->yaw = 0.0F;
    bot->pitch = 45.0F;
    char command[512];
    const char *setup[4];
    char fill_air[256], fill_grass[256], give[256];
    snprintf(fill_air, sizeof(fill_air), "fill %d -60 %d %d -50 %d air", (int)(tx - 16),
        (int)(tz - 16), (int)(tx + 16), (int)(tz + 16));
    snprintf(fill_grass, sizeof(fill_grass), "fill %d -61 %d %d -61 %d grass_block",
        (int)(tx - 16), (int)(tz - 16), (int)(tx + 16), (int)(tz + 16));
    snprintf(give, sizeof(give), "item replace entity %s hotbar.0 with torch 16", bot->user);
    setup[0] = fill_air;
    setup[1] = fill_grass;
    setup[2] = give;
    for (size_t i = 0; i < 3U; i++) {
        if (!bot_command(bot, setup[i], error, sizeof(error))) {
            snprintf(row->note, sizeof(row->note), "%s", error);
            return 1U;
        }
    }
    if (!bot_select(bot, 0) || !bot_settle(bot)) {
        snprintf(row->note, sizeof(row->note), "setup: %s", bot->disconnect_reason);
        return 1U;
    }
    if (lc->roof) {
        snprintf(command, sizeof(command), "fill %d -57 %d %d -57 %d stone", (int)(tx - 3),
            (int)(tz - 3), (int)(tx + 3), (int)(tz + 3));
        if (!bot_command(bot, command, error, sizeof(error)) || !wait_block(bot, tx, -57, tz, false)) {
            snprintf(row->note, sizeof(row->note), "roof: %s", error);
            return 1U;
        }
        snprintf(row->change, sizeof(row->change), "roof built (console)");
        light_compare(bot, o, tx, ty, tz, row);
        row = &rows[++count];
        memset(row, 0, sizeof(*row));
        row->name = lc->name;
        row->status = "ERROR";
    }
    /* place: use_item_on the top face of the grass below */
    {
        unsigned char storage[64];
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        bot->sequence++;
        mc_packet_varint(&packet, 0);                       /* MAIN_HAND */
        mc_packet_i64(&packet, block_pos_long(tx, ty - 1, tz));
        mc_packet_varint(&packet, 1);                       /* Direction.UP */
        mc_packet_float(&packet, 0.5F);
        mc_packet_float(&packet, 1.0F);
        mc_packet_float(&packet, 0.5F);
        mc_packet_bool(&packet, false);
        mc_packet_bool(&packet, false);
        mc_packet_varint(&packet, bot->sequence);
        mc_world_set_prediction_sequence(mc_session_world(bot->session), bot->sequence);
        snprintf(row->change, sizeof(row->change), "torch placed (use_item_on)");
        if (packet.failed || mc_client_send(mc_session_client(bot->session), SB_USE_ITEM_ON,
                packet.data, packet.length, error, sizeof(error)) != 0
            || !wait_block(bot, tx, ty, tz, false)) {
            snprintf(row->note, sizeof(row->note), "the torch was not placed %s", error);
            return count + 1U;
        }
        light_compare(bot, o, tx, ty, tz, row);
    }
    if (lc->roof && count + 2U < capacity) {
        row = &rows[++count];
        memset(row, 0, sizeof(*row));
        row->name = lc->name;
        row->status = "ERROR";
        snprintf(row->change, sizeof(row->change), "roof removed (console)");
        snprintf(command, sizeof(command), "fill %d -57 %d %d -57 %d air", (int)(tx - 3),
            (int)(tz - 3), (int)(tx + 3), (int)(tz + 3));
        if (!bot_command(bot, command, error, sizeof(error)) || !wait_block(bot, tx, -57, tz, true)) {
            snprintf(row->note, sizeof(row->note), "roof: %s", error);
            return count + 1U;
        }
        light_compare(bot, o, tx, ty, tz, row);
    }
    /* break: player_action START_DESTROY_BLOCK, a torch breaks at once */
    row = &rows[++count];
    memset(row, 0, sizeof(*row));
    row->name = lc->name;
    row->status = "ERROR";
    snprintf(row->change, sizeof(row->change), "torch broken (player_action)");
    {
        unsigned char storage[64];
        McPacket packet;
        mc_packet_init(&packet, storage, sizeof(storage));
        bot->sequence++;
        mc_packet_varint(&packet, 0);                       /* START_DESTROY_BLOCK */
        mc_packet_i64(&packet, block_pos_long(tx, ty, tz));
        mc_packet_u8(&packet, 1U);                          /* Direction.UP */
        mc_packet_varint(&packet, bot->sequence);
        mc_world_set_prediction_sequence(mc_session_world(bot->session), bot->sequence);
        if (packet.failed || mc_client_send(mc_session_client(bot->session), SB_PLAYER_ACTION,
                packet.data, packet.length, error, sizeof(error)) != 0
            || !wait_block(bot, tx, ty, tz, true)) {
            snprintf(row->note, sizeof(row->note), "the torch was not broken %s", error);
            return count + 1U;
        }
        light_compare(bot, o, tx, ty, tz, row);
    }
    return count + 1U;
}

/* ---------------------------------------------------------------- main */

static void print_details(const StrList *details)
{
    for (size_t i = 0; i < details->count && i < LIVE_DETAIL_LIMIT; i++) {
        printf("      %s\n", details->items[i]);
    }
    if (details->count > LIVE_DETAIL_LIMIT) {
        printf("      ... %zu more\n", details->count - LIVE_DETAIL_LIMIT);
    }
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    const char *port_env = getenv("MC_LOCAL_SERVER_PORT");
    long port = port_env != NULL ? strtol(port_env, NULL, 10) : 25568L;
    const char *user = "PhysBot2";
    const char *observer_user = "PhysBot1";
    const char *server_dir = "tools/live/.work/inventory-live";
    const char *trace_dir = "tests/fixtures/inventory/client";
    const char *only = NULL;
    bool list = false, light = true, self_check = false;
    for (int i = 1; i < argc; i++) {
        const bool has_value = i + 1 < argc;
        if (strcmp(argv[i], "--host") == 0 && has_value) host = argv[++i];
        else if (strcmp(argv[i], "--port") == 0 && has_value) port = strtol(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--user") == 0 && has_value) user = argv[++i];
        else if (strcmp(argv[i], "--observer") == 0 && has_value) observer_user = argv[++i];
        else if (strcmp(argv[i], "--server-dir") == 0 && has_value) server_dir = argv[++i];
        else if (strcmp(argv[i], "--trace-dir") == 0 && has_value) trace_dir = argv[++i];
        else if (strcmp(argv[i], "--only") == 0 && has_value) only = argv[++i];
        else if (strcmp(argv[i], "--no-light") == 0) light = false;
        else if (strcmp(argv[i], "--self-check") == 0) self_check = true;
        else if (strcmp(argv[i], "--list") == 0) list = true;
        else die("usage: inventory_live [--host H] [--port P] [--user NAME] [--observer NAME] "
                 "[--server-dir DIR] [--trace-dir DIR] [--only a,b] [--no-light] [--list] "
                 "[--self-check]");
    }
    if (port <= 0L || port > 65535L) die("bad port %ld", port);
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (size_t i = 0; i < sizeof(PACKET_IDS) / sizeof(PACKET_IDS[0]); i++) {
        const int32_t id = mc_packet_id(MC_MEDIUM_PROTOCOL, MC_STATE_PLAY,
            PACKET_IDS[i].direction, PACKET_IDS[i].name);
        if (id != PACKET_IDS[i].id) {
            die("packet %s is %d in protocol 777, expected %d", PACKET_IDS[i].name, (int)id,
                (int)PACKET_IDS[i].id);
        }
    }

    /* the client recordings, by name */
    DIR *directory = opendir(trace_dir);
    if (directory == NULL) die("cannot open %s", trace_dir);
    char **names = NULL;
    size_t name_count = 0U;
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        const size_t length = strlen(entry->d_name);
        if (length > 6U && strcmp(entry->d_name + length - 6U, ".trace") == 0) {
            names = xrealloc(names, (name_count + 1U) * sizeof(char *));
            names[name_count] = xstrdup(entry->d_name);
            names[name_count][length - 6U] = '\0';
            name_count++;
        }
    }
    closedir(directory);
    if (name_count > 0U) qsort(names, name_count, sizeof(char *), compare_names);
    Scenario *scenarios = NULL;
    size_t count = 0U;
    char error[1024];
    for (size_t i = 0; i < name_count; i++) {
        if (selected(only, names[i])) {
            scenarios = xrealloc(scenarios, (count + 1U) * sizeof(Scenario));
            if (!load_trace(&scenarios[count], trace_dir, names[i], user, error, sizeof(error))) {
                die("%s", error);
            }
            count++;
        }
        free(names[i]);
    }
    free(names);
    size_t light_count = 0U;
    size_t light_index[sizeof(LIGHT_CASES) / sizeof(LIGHT_CASES[0])];
    for (size_t i = 0; light && i < sizeof(LIGHT_CASES) / sizeof(LIGHT_CASES[0]); i++) {
        if (selected(only, LIGHT_CASES[i].name)) light_index[light_count++] = i;
    }
    if (count == 0U && light_count == 0U) die("no scenario selected");
    if (list) {
        for (size_t i = 0; i < count; i++) {
            printf("%-38s %4zu ticks %3zu actions  %s\n", scenarios[i].name, scenarios[i].ticks,
                scenarios[i].actions, scenarios[i].description);
        }
        for (size_t i = 0; i < light_count; i++) printf("%s\n", LIGHT_CASES[light_index[i]].name);
        return 0;
    }

    Bot bot;
    memset(&bot, 0, sizeof(bot));
    bot.host = host;
    bot.port = (uint16_t)port;
    bot.user = user;
    bot.pending_open = -1;
    bot.self_check = self_check;
    snapshot_init(&bot.snap);
    snprintf(bot.fifo, sizeof(bot.fifo), "%s/console.fifo", server_dir);
    snprintf(bot.log_path, sizeof(bot.log_path), "%s/console.log", server_dir);
    struct stat info;
    if (stat(bot.log_path, &info) != 0) {
        die("no server log at %s (start it with tools/live/local_server.py --port %ld --dir %s "
            "start)", bot.log_path, port, server_dir);
    }
    bot.log_pos = (long)info.st_size;
    printf("inventory_live: %s on %s:%ld, %zu recordings, %zu light cases\n", user, host, port,
        count, light_count);
    if (!bot_connect(&bot, error, sizeof(error))) die("connect: %s", error);

    int failed = 0;
    Result *results = xrealloc(NULL, (count == 0U ? 1U : count) * sizeof(Result));
    for (size_t i = 0; i < count; i++) {
        Result *r = &results[i];
        memset(r, 0, sizeof(*r));
        printf("[%zu/%zu] %s (%zu ticks, %zu actions)\n", i + 1U, count, scenarios[i].name,
            scenarios[i].ticks, scenarios[i].actions);
        if (bot.disconnected) {
            printf("    reconnecting\n");
            if (!bot_connect(&bot, error, sizeof(error))) die("reconnect: %s", error);
        }
        run_inventory(&bot, &scenarios[i], r);
        printf("    %s: actions %zu/%zu, sends %zu/%zu, states %zu/%zu, server updates %u, "
               "corrections %u, offhand %zu/%zu, final diff %ld, start diff %zu%s%s\n",
            r->status, r->actions_ok, r->actions, r->sends_same, r->actions, r->states_same,
            r->states_total, r->server_updates, r->corrections, r->offhand_ok, r->offhand_total,
            r->final_diff, r->start_diff, r->note[0] != '\0' ? ": " : "", r->note);
        print_details(&r->details);
        for (size_t k = 0; k < sizeof(KNOWN_DIFFERENCES) / sizeof(KNOWN_DIFFERENCES[0]); k++) {
            if (strcmp(scenarios[i].name, KNOWN_DIFFERENCES[k].name) == 0
                && (r->sends_same < r->actions || r->states_same < r->states_total
                    || r->final_diff > 0)) {
                printf("      known: %s\n", KNOWN_DIFFERENCES[k].note);
            }
        }
        if (strcmp(r->status, "PASS") != 0) failed++;
    }

    LightResult light_rows[16];
    size_t light_row_count = 0U;
    if (light_count > 0U) {
        Observer observer;
        memset(&observer, 0, sizeof(observer));
        observer.user = observer_user;
        if (bot.disconnected && !bot_connect(&bot, error, sizeof(error))) {
            die("reconnect: %s", error);
        }
        if (!observer_connect(&bot, &observer, error, sizeof(error))) {
            die("observer %s: %s", observer_user, error);
        }
        for (size_t i = 0; i < light_count; i++) {
            printf("[light %zu/%zu] %s\n", i + 1U, light_count, LIGHT_CASES[light_index[i]].name);
            const size_t rows = run_light_case(&bot, &observer, light_index[i],
                light_rows + light_row_count, sizeof(light_rows) / sizeof(light_rows[0])
                    - light_row_count);
            for (size_t j = 0; j < rows; j++) {
                const LightResult *row = &light_rows[light_row_count + j];
                printf("    %s: %s, %zu values, sky diff %zu, block diff %zu%s%s\n", row->change,
                    row->status, row->compared, row->sky_diff, row->block_diff,
                    row->note[0] != '\0' ? ": " : "", row->note);
                if (strcmp(row->status, "PASS") != 0) failed++;
            }
            light_row_count += rows;
        }
        bot.observer = NULL;
        observer_free(&observer);
    }

    if (count > 0U) {
        printf("\n| scenario | menus | actions as recorded | sends = real client | "
               "state after action = real client | server updates (real client got them too) | "
               "corrections | offhand | final = real client | result |\n");
        printf("|---|---|---|---|---|---|---|---|---|---|\n");
        for (size_t i = 0; i < count; i++) {
            const Result *r = &results[i];
            char offhand[32] = "-", final_text[32] = "-";
            if (r->offhand_total > 0U) {
                snprintf(offhand, sizeof(offhand), "%zu/%zu", r->offhand_ok, r->offhand_total);
            }
            if (r->final_diff == 0) snprintf(final_text, sizeof(final_text), "yes");
            else if (r->final_diff > 0) snprintf(final_text, sizeof(final_text), "no (%ld)", r->final_diff);
            printf("| %s | %s | %zu/%zu | %zu/%zu | %zu/%zu | %u | %u | %s | %s | %s%s%s |\n",
                scenarios[i].name, r->menus, r->actions_ok, r->actions, r->sends_same,
                r->actions, r->states_same, r->states_total, r->server_updates, r->corrections,
                offhand, final_text, r->status, r->note[0] != '\0' ? ": " : "", r->note);
        }
    }
    if (light_row_count > 0U) {
        printf("\n| light case | change | values compared | sky diff | block diff | "
               "torch sky/block client | torch sky/block server | result |\n");
        printf("|---|---|---|---|---|---|---|---|\n");
        for (size_t i = 0; i < light_row_count; i++) {
            const LightResult *row = &light_rows[i];
            printf("| %s | %s | %zu | %zu | %zu | %d/%d | %d/%d | %s%s%s |\n", row->name,
                row->change, row->compared, row->sky_diff, row->block_diff, row->client_sky,
                row->client_block, row->server_sky, row->server_block, row->status,
                row->note[0] != '\0' ? ": " : "", row->note);
        }
    }
    printf("\n%s live inventory: %d failed of %zu recordings and %zu light checks\n",
        failed == 0 ? "PASS" : "FAIL", failed, count, light_row_count);

    if (bot.session != NULL) {
        mc_client_disconnect(mc_session_client(bot.session));
        mc_session_destroy(bot.session);
    }
    for (size_t i = 0; i < count; i++) {
        strlist_free(&results[i].details);
        scenario_free(&scenarios[i]);
    }
    free(scenarios);
    free(results);
    free(bot.log);
    free(bot.entities);
    pkts_free(&bot.sent);
    strlist_free(&bot.details);
    snapshot_free(&bot.snap);
    return failed == 0 ? 0 : 1;
}
