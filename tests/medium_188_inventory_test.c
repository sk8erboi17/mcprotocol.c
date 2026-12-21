/* Replays traces of the vanilla 1.8.8 client on the protocol 47 inventory and
 * hands of api.c and compares every slot and every packet of every operation.
 *
 *   medium_188_inventory_test              the traces in MC_TRACE_DIR, by default
 *                                          tests/fixtures/inventory188
 *   medium_188_inventory_test FILE...      these traces ("-" is stdin)
 *
 * MC_TRACE_EXPECT fails the run unless exactly that many cases were replayed.
 * InventoryOracle and HandsOracle of tools/physics188_oracle write the traces
 * and document the format; they may be gzipped. */

#include "api.h"

#include <dirent.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <zlib.h>

#if !MC_MEDIUM_AVAILABLE
int main(void)
{
    puts("SKIP medium_188_inventory_test: MEDIUM is not available in this build");
    return 0;
}
#else

#define MAX_LINE (1 << 21)
#define MAX_PACKETS (1 << 20)
#define MAX_SLOTS 300
#define PROPERTIES 16
#define MAX_ENTITIES 64
#define PLAYER_ID 4711
#define WORLD 16 /* the blocks HandsOracle watches: 0..15, from WORLD_Y */
#define WORLD_Y 60

typedef struct {
    int32_t id;
    char *state, *metadata;
} Entity;

typedef struct {
    Mc188World *world;
    Mc188Player *player;
    long seed;
    long operation;
    bool failed;
    const char *file;

    /* what vanilla has */
    char *slots[MAX_SLOTS];
    char *inventory[MC188_INVENTORY_SLOTS];
    char *carried;
    int32_t animations[MC188_INVENTORY_SLOTS];
    int32_t properties[PROPERTIES];
    int32_t window, slot_count, selected, screen, request;
    int32_t blocks[WORLD][WORLD][WORLD]; /* y z x */
    char breaking[128], using[16], player_state[256];
    char *view;
    char present[1024]; /* the ids of the other entities */
    Entity entities[MAX_ENTITIES];
    size_t entity_count;
    bool ticked; /* the last operation was a tick */
    char sign[8192]; /* the place and the lines of the open sign editor, in hex */

    size_t packets_size;
    size_t last_size; /* what the last operation sent */
} Replay;

static char packets[MAX_PACKETS]; /* " id:hex" for each packet of the operation */
static long cases_run, cases_failed, operations_run, values_compared;

static void fail(Replay *r, const char *what)
{
    if (!r->failed) {
        printf("FAIL %s case %ld operation %ld: %.2000s\n", r->file, r->seed, r->operation, what);
        cases_failed++;
    }
    r->failed = true;
}

static void put_hex(char *text, size_t *size, size_t capacity, const unsigned char *data, size_t count)
{
    static const char digits[] = "0123456789abcdef";
    if (count > (capacity - *size) / 2U) return;
    for (size_t i = 0; i < count; i++) {
        text[(*size)++] = digits[data[i] >> 4];
        text[(*size)++] = digits[data[i] & 15U];
    }
}

static void capture(void *userdata, int32_t packet_id, const unsigned char *payload, size_t size)
{
    Replay *r = userdata;
    if (r->packets_size + size * 2U + 32U > sizeof(packets)) {
        fail(r, "too many packets");
        return;
    }
    r->packets_size += (size_t)snprintf(packets + r->packets_size, 16U, " %x:", (unsigned)packet_id);
    put_hex(packets, &r->packets_size, sizeof(packets), payload, size);
    packets[r->packets_size] = '\0';
}

/* ---- a line is a keyword and fields ---- */

static int32_t next_int(char **cursor)
{
    return (int32_t)strtol(*cursor, cursor, 10);
}

static char *next_word(char **cursor)
{
    char *word = *cursor + strspn(*cursor, " ");
    char *end = word + strcspn(word, " ");
    *cursor = end;
    if (*end != '\0') {
        *end = '\0';
        *cursor = end + 1;
    }
    return word;
}

static unsigned char *from_hex(const char *text, size_t *size)
{
    const size_t digits = strlen(text);
    unsigned char *data = malloc(digits / 2U + 1U);
    if (data == NULL) abort();
    for (size_t i = 0; i < digits / 2U; i++) {
        const char pair[3] = {text[2U * i], text[2U * i + 1U], '\0'};
        data[i] = (unsigned char)strtoul(pair, NULL, 16);
    }
    data[digits / 2U] = 0U;
    *size = digits / 2U;
    return data;
}

static void read_stack(char *text, Mc188ItemStack *stack)
{
    mc188_item_stack_init(stack);
    if (strcmp(text, "-") == 0) return;
    stack->id = (int32_t)strtol(text, &text, 10);
    stack->count = (int32_t)strtol(text + 1, &text, 10);
    stack->damage = (int32_t)strtol(text + 1, &text, 10);
    if (text[1] != '\0') stack->nbt = from_hex(text + 1, &stack->nbt_size);
}

static const char *write_stack(const Mc188ItemStack *stack)
{
    static char text[MAX_LINE];
    if (stack == NULL) return "-";
    size_t size = (size_t)snprintf(text, 64U, "%" PRId32 ":%" PRId32 ":%" PRId32 ":", stack->id, stack->count,
        stack->damage);
    if (stack->nbt != NULL) put_hex(text, &size, sizeof(text), stack->nbt, stack->nbt_size);
    text[size] = '\0';
    return text;
}

/* ---- comparing ---- */

static void remember(char **slot, const char *text)
{
    free(*slot);
    *slot = strcmp(text, "-") == 0 ? NULL : strdup(text);
}

static void compare(Replay *r, const char *what, int32_t index, const Mc188ItemStack *got, const char *want)
{
    const char *text = write_stack(got);
    values_compared++;
    if (strcmp(text, want == NULL ? "-" : want) == 0) return;
    char message[2048];
    (void)snprintf(message, sizeof(message), "%s %" PRId32 " is %.900s, vanilla %.900s", what, index, text,
        want == NULL ? "-" : want);
    fail(r, message);
}

static void compare_number(Replay *r, const char *what, int32_t index, int32_t got, int32_t want)
{
    values_compared++;
    if (got == want) return;
    char message[160];
    (void)snprintf(message, sizeof(message), "%s %" PRId32 " is %" PRId32 ", vanilla %" PRId32, what, index, got,
        want);
    fail(r, message);
}

static void compare_packets(Replay *r, const char *want)
{
    values_compared++;
    if (strcmp(packets, want) != 0) {
        size_t at = 0U;
        while (packets[at] == want[at]) at++;
        at = at < 40U ? 0U : at - 40U;
        char message[2048];
        (void)snprintf(message, sizeof(message), "sent (from %zu)%.900s, vanilla%.900s", at, packets + at, want + at);
        fail(r, message);
    }
    r->packets_size = 0U;
    packets[0] = '\0';
}

static void compare_text(Replay *r, const char *what, const char *got, const char *want)
{
    values_compared++;
    if (strcmp(got, want) == 0) return;
    char message[640];
    (void)snprintf(message, sizeof(message), "%s is %s, vanilla %s", what, got, want);
    fail(r, message);
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static Entity *find_entity(Replay *r, int32_t id)
{
    for (size_t i = 0; i < r->entity_count; i++) {
        if (r->entities[i].id == id) return &r->entities[i];
    }
    if (r->entity_count == MAX_ENTITIES) {
        fail(r, "too many entities");
        return &r->entities[0];
    }
    Entity *entity = &r->entities[r->entity_count++];
    memset(entity, 0, sizeof(*entity));
    entity->id = id;
    return entity;
}

static void describe_metadata(const Replay *r, int32_t id, char *text, size_t size)
{
    size_t at = (size_t)snprintf(text, size, "%" PRId32, id);
    for (int32_t i = 0; i < 32 && at < size; i++) {
        Mc188Metadata v;
        if (!mc188_world_entity_metadata(r->world, id, i, &v)) continue;
        at += (size_t)snprintf(text + at, size - at, " %d:%d:", (int)i, (int)v.type);
        if (at >= size) break;
        if (v.type <= 2) {
            at += (size_t)snprintf(text + at, size - at, "%" PRId32, v.integer);
        } else if (v.type == 3) {
            at += (size_t)snprintf(text + at, size - at, "%" PRIx32, float_bits(v.number));
        } else if (v.type == 4) {
            at += (size_t)snprintf(text + at, size - at, "%.*s", (int)v.string.size,
                v.string.size == 0U ? "" : (const char *)v.string.data);
        } else if (v.type == 5 && v.item != NULL) {
            at += (size_t)snprintf(text + at, size - at, "%" PRId32 ",%" PRId32 ",%" PRId32, v.item->id,
                v.item->count, v.item->damage);
        } else if (v.type == 5) {
            at += (size_t)snprintf(text + at, size - at, "-1");
        } else if (v.type == 7) {
            at += (size_t)snprintf(text + at, size - at, "%" PRIx32 ",%" PRIx32 ",%" PRIx32,
                float_bits(v.numbers[0]), float_bits(v.numbers[1]), float_bits(v.numbers[2]));
        } else {
            at += (size_t)snprintf(text + at, size - at, "?");
        }
    }
}

static void compare_entities(Replay *r)
{
    static char text[16384];
    char present[sizeof(r->present)] = "";
    size_t at = 0U;
    Mc188EntityState s;
    for (size_t i = 0; i < mc188_world_entity_count(r->world) && at < sizeof(present); i++) {
        if (!mc188_world_entity_at(r->world, i, &s)) continue;
        at += (size_t)snprintf(present + at, sizeof(present) - at, "%s%" PRId32, at == 0U ? "" : " ", s.id);
    }
    compare_text(r, "the entities", present, r->present);
    for (size_t i = 0; i < mc188_world_entity_count(r->world) && !r->failed; i++) {
        if (!mc188_world_entity_at(r->world, i, &s)) continue;
        const Entity *want = find_entity(r, s.id);
        (void)snprintf(text, sizeof(text), "%" PRId32 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64
            " %" PRIx64 " %" PRIx32 " %" PRIx32 " %" PRId32 " %" PRId32 " %d %" PRId32 " %" PRId32 " %" PRId32, s.id,
            double_bits(s.x), double_bits(s.y), double_bits(s.z), double_bits(s.motion_x), double_bits(s.motion_y),
            double_bits(s.motion_z), float_bits(s.yaw), float_bits(s.pitch), s.hurt_time, s.death_time,
            s.is_dead ? 1 : 0, s.vehicle_id, s.rider_id, s.leash_id);
        compare_text(r, "entity", text, want->state == NULL ? "unknown" : want->state);
        describe_metadata(r, s.id, text, sizeof(text));
        compare_text(r, "metadata", text, want->metadata == NULL ? "unknown" : want->metadata);
    }
}

/* Float.floatToIntBits: one NaN only */
static uint32_t java_bits(float value)
{
    return value == value ? float_bits(value) : UINT32_C(0x7FC00000);
}

static void compare_view(Replay *r)
{
    static char text[MAX_LINE];
    static const char *const names[] = {"swing", "prev swing", "body yaw", "prev body yaw", "head yaw", "prev head yaw",
        "limb swing", "limb swing amount", "prev limb swing amount", "walked", "prev walked", "camera yaw", "prev camera yaw",
        "camera pitch", "prev camera pitch", "arm yaw", "prev arm yaw", "arm pitch", "prev arm pitch", "portal",
        "prev portal", "cape x", "cape y", "cape z", "prev cape x", "prev cape y", "prev cape z", "fov", "prev fov",
        "equipped", "prev equipped", "item in hand"};
    Mc188PlayerView v;
    mc188_player_view(r->player, &v);
    const float first[] = {v.swing_progress, v.prev_swing_progress, v.body_yaw, v.prev_body_yaw, v.head_yaw,
        v.prev_head_yaw, v.limb_swing, v.limb_swing_amount, v.prev_limb_swing_amount, v.walked, v.prev_walked, v.camera_yaw,
        v.prev_camera_yaw, v.camera_pitch, v.prev_camera_pitch, v.arm_yaw, v.prev_arm_yaw, v.arm_pitch, v.prev_arm_pitch,
        v.portal, v.prev_portal}, last[] = {v.fov, v.prev_fov, v.equipped, v.prev_equipped};
    size_t at = 0U;
    for (size_t i = 0; i < sizeof(first) / sizeof(first[0]); i++) {
        at += (size_t)snprintf(text + at, sizeof(text) - at, "%" PRIx32 " ", java_bits(first[i]));
    }
    for (size_t i = 0; i < 6U; i++) {
        at += (size_t)snprintf(text + at, sizeof(text) - at, "%" PRIx64 " ", double_bits(i < 3U ? v.cape[i] : v.prev_cape[i - 3U]));
    }
    for (size_t i = 0; i < 4U; i++) at += (size_t)snprintf(text + at, sizeof(text) - at, "%" PRIx32 " ", java_bits(last[i]));
    (void)snprintf(text + at, sizeof(text) - at, "%s", write_stack(v.in_hand));
    const char *want = r->view == NULL ? "" : r->view;
    values_compared++;
    if (strcmp(text, want) == 0) return;
    const char *got = text;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        const size_t mine = strcspn(got, " "), vanilla = strcspn(want, " ");
        if (mine != vanilla || memcmp(got, want, mine) != 0) {
            char message[640];
            (void)snprintf(message, sizeof(message), "view: %s is %.*s, vanilla %.*s", names[i], (int)(mine > 200U ? 200U : mine),
                got, (int)(vanilla > 200U ? 200U : vanilla), want);
            fail(r, message);
            return;
        }
        got += got[mine] == ' ' ? mine + 1U : mine;
        want += want[vanilla] == ' ' ? vanilla + 1U : vanilla;
    }
}

static void compare_hands(Replay *r)
{
    for (int32_t y = 0; y < WORLD; y++) {
        for (int32_t z = 0; z < WORLD; z++) {
            for (int32_t x = 0; x < WORLD; x++) {
                const int32_t got = mc188_world_get_block(r->world, x, WORLD_Y + y, z);
                values_compared++;
                if (got == r->blocks[y][z][x]) continue;
                char message[160];
                (void)snprintf(message, sizeof(message), "block %d %d %d is %d:%d, vanilla %d:%d", (int)x,
                    (int)(WORLD_Y + y), (int)z, (int)(got >> 4), (int)(got & 15), (int)(r->blocks[y][z][x] >> 4),
                    (int)(r->blocks[y][z][x] & 15));
                fail(r, message);
            }
        }
    }
    char text[256];
    int32_t position[3] = {0, 0, 0}, stage = -1, left = 0;
    if (!mc188_player_break_state(r->player, position, &stage)) stage = -1;
    (void)snprintf(text, sizeof(text), "%" PRIx32 " %" PRId32 " %" PRId32 " %" PRId32 " %" PRId32,
        float_bits(mc188_player_break_progress(r->player)), stage, position[0], position[1], position[2]);
    compare_text(r, "breaking", text, r->breaking);
    if (mc188_player_item_in_use(r->player, &left) == NULL) (void)snprintf(text, sizeof(text), "-");
    else (void)snprintf(text, sizeof(text), "%" PRId32, left);
    compare_text(r, "item in use", text, r->using);
    Mc188State s;
    Mc188PlayerInfo i;
    mc188_player_state(r->player, &s);
    mc188_player_info(r->player, &i);
    (void)snprintf(text, sizeof(text), "%" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %" PRIx64 " %d %d %" PRIx32
        " %" PRIx32 " %" PRIx32 " %" PRIx32,
        double_bits(s.x), double_bits(s.y), double_bits(s.z), double_bits(s.motion_x), double_bits(s.motion_y),
        double_bits(s.motion_z), (s.on_ground ? 1 : 0) | (s.sprinting ? 2 : 0) | (s.flying ? 4 : 0),
        (int)mc188_player_food(r->player), float_bits(s.yaw), float_bits(s.pitch), float_bits(i.saturation),
        float_bits(i.health));
    Mc188Effect effect;
    for (size_t n = 0; mc188_player_effect_at(r->player, n, &effect); n++) {
        const size_t size = strlen(text);
        (void)snprintf(text + size, sizeof(text) - size, " %d:%d:%d", (int)effect.id, (int)effect.amplifier,
            (int)effect.duration);
    }
    compare_text(r, "player", text, r->player_state);
    compare_view(r);
    compare_entities(r);
}

static void compare_sign(Replay *r)
{
    static char text[sizeof(r->sign)];
    int32_t at[3];
    const char *lines[4];
    size_t size;
    values_compared++;
    if (!mc188_player_sign(r->player, at, lines)) {
        (void)snprintf(text, sizeof(text), "-");
    } else {
        size = (size_t)snprintf(text, sizeof(text), "%d %d %d", (int)at[0], (int)at[1], (int)at[2]);
        for (int i = 0; i < 4; i++) {
            size += (size_t)snprintf(text + size, sizeof(text) - size, " ");
            for (const char *c = lines[i]; *c != '\0' && size + 3U < sizeof(text); c++) {
                size += (size_t)snprintf(text + size, sizeof(text) - size, "%02x", (unsigned)(unsigned char)*c);
            }
        }
    }
    if (strcmp(text, r->sign) == 0) return;
    char message[640];
    (void)snprintf(message, sizeof(message), "sign: %.300s, vanilla %.300s", text, r->sign);
    fail(r, message);
}

static void compare_state(Replay *r)
{
    Mc188WindowInfo info;
    if (r->ticked) {
        compare_number(r, "screen asked for", 0, (int32_t)mc188_player_screen_request(r->player, NULL, NULL), r->request);
        compare_hands(r);
    }
    r->ticked = false;
    r->request = 0;
    compare_number(r, "screen", 0, (int32_t)mc188_player_screen(r->player), r->screen);
    compare_sign(r);
    compare_packets(r, "");
    mc188_player_window(r->player, &info);
    compare_number(r, "window", 0, info.window_id, r->window);
    compare_number(r, "slot count", 0, info.slot_count, r->slot_count);
    for (int32_t i = 0; i < r->slot_count; i++) {
        compare(r, "window slot", i, mc188_player_window_slot(r->player, i), r->slots[i]);
    }
    for (int32_t i = 0; i < MC188_INVENTORY_SLOTS; i++) {
        compare(r, "inventory slot", i, mc188_player_inventory_slot(r->player, i), r->inventory[i]);
        compare_number(r, "animation", i, mc188_player_slot_animation(r->player, i), r->animations[i]);
    }
    compare(r, "carried stack", 0, mc188_player_carried_item(r->player), r->carried);
    for (int32_t i = 0; i < PROPERTIES; i++) {
        compare_number(r, "property", i, mc188_player_window_property(r->player, i), r->properties[i]);
    }
    compare_number(r, "selected slot", 0, mc188_player_selected_slot(r->player), r->selected);
}

/* ---- a case ---- */

static void close_case(Replay *r)
{
    for (int i = 0; i < MAX_SLOTS; i++) remember(&r->slots[i], "-");
    for (int i = 0; i < MC188_INVENTORY_SLOTS; i++) remember(&r->inventory[i], "-");
    remember(&r->carried, "-");
    remember(&r->view, "-");
    for (size_t i = 0; i < r->entity_count; i++) {
        free(r->entities[i].state);
        free(r->entities[i].metadata);
    }
    r->entity_count = 0U;
    r->present[0] = '\0';
    mc188_player_destroy(r->player);
    mc188_world_destroy(r->world);
    r->player = NULL;
    r->world = NULL;
}

static void open_case(Replay *r, long seed)
{
    static const McUuid uuid = {{0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 2}};
    McError error;
    close_case(r);
    r->seed = seed;
    r->operation = 0;
    r->failed = false;
    r->window = 0;
    r->slot_count = 45;
    r->selected = 0;
    r->screen = r->request = 0;
    (void)snprintf(r->sign, sizeof(r->sign), "-");
    r->packets_size = 0U;
    packets[0] = '\0';
    memset(r->properties, 0, sizeof(r->properties));
    memset(r->animations, 0, sizeof(r->animations));
    memset(r->blocks, 0, sizeof(r->blocks));
    (void)strcpy(r->breaking, "0 -1 0 0 0");
    (void)strcpy(r->using, "-");
    r->player_state[0] = '\0';
    r->ticked = false;
    r->world = mc188_world_create(&error);
    r->player = r->world == NULL ? NULL : mc188_player_create(r->world, &error);
    if (r->player == NULL) {
        fail(r, mc_error_name(error.code));
        return;
    }
    mc188_player_set_entity_id(r->player, PLAYER_ID);
    mc188_player_set_uuid(r->player, &uuid);
    cases_run++;
}

static void packet(Replay *r, char *cursor)
{
    McError error;
    size_t size = 0U;
    const int32_t id = (int32_t)strtol(next_word(&cursor), NULL, 16);
    unsigned char *body = from_hex(next_word(&cursor), &size);
    if (!mc188_world_apply_packet(r->world, id, body, size, &error)
        || !mc188_player_apply_packet(r->player, id, body, size, capture, r, &error)) {
        char text[80];
        (void)snprintf(text, sizeof(text), "packet %x of %zu bytes: %s", (unsigned)id, size, mc_error_name(error.code));
        fail(r, text);
    }
    free(body);
}

static double next_double(char **cursor)
{
    const uint64_t bits = strtoull(next_word(cursor), NULL, 16);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static float next_float(char **cursor)
{
    const uint32_t bits = (uint32_t)strtoul(next_word(cursor), NULL, 16);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

/* One tick, as a session runs it */
static bool tick(Replay *r, char *cursor, McError *error)
{
    Mc188SessionInput input;
    Mc188Hit hit;
    memset(&input, 0, sizeof(input));
    memset(&hit, 0, sizeof(hit));
    const int32_t keys = next_int(&cursor);
    input.keys.forward = (keys & 1) != 0;
    input.keys.backward = (keys & 2) != 0;
    input.keys.left = (keys & 4) != 0;
    input.keys.right = (keys & 8) != 0;
    input.keys.jump = (keys & 16) != 0;
    input.keys.sneak = (keys & 32) != 0;
    input.keys.sprint = (keys & 64) != 0;
    input.keys.yaw = next_float(&cursor);
    input.keys.pitch = next_float(&cursor);
    input.attack = next_int(&cursor) != 0;
    input.use = next_int(&cursor) != 0;
    input.attack_presses = next_int(&cursor);
    input.use_presses = next_int(&cursor);
    input.pick_presses = next_int(&cursor);
    input.drop_presses = next_int(&cursor);
    input.drop_whole_stack = next_int(&cursor) != 0;
    input.hotbar = next_int(&cursor);
    const int32_t type = next_int(&cursor);
    hit.type = (Mc188HitType)type;
    hit.x = next_int(&cursor);
    hit.y = next_int(&cursor);
    hit.z = next_int(&cursor);
    hit.side = next_int(&cursor);
    hit.hit_x = next_double(&cursor);
    hit.hit_y = next_double(&cursor);
    hit.hit_z = next_double(&cursor);
    hit.entity_id = next_int(&cursor);
    r->ticked = true;
    return mc188_player_update_controller(r->player, capture, r, error)
        && mc188_player_handle_input(r->player, &input, type < 0 ? NULL : &hit, capture, r, error)
        && mc188_world_tick(r->world, r->player, &input.keys, capture, r, error);
}

static void run_line(Replay *r, char *line)
{
    McError error;
    char *cursor = line;
    const char *key = next_word(&cursor);
    bool ok = true;
    if (strcmp(key, "case") == 0) {
        open_case(r, strtol(cursor, NULL, 10));
        return;
    }
    if (r->failed || r->player == NULL) return;
    if (key[0] >= 'a' && strchr("wsicqmhdz", key[0]) == NULL) {
        mc188_player_set_random_seed(r->player, ++r->operation);
        mc188_world_set_seed(r->world, r->operation);
        mc188_world_set_random_seed(r->world, r->operation);
        operations_run++;
    }
    switch (key[0]) {
    case 'p': packet(r, cursor); break;
    case 'g': {
        Mc188ItemStack stack;
        const int32_t slot = next_int(&cursor);
        read_stack(next_word(&cursor), &stack);
        ok = mc188_player_set_inventory_slot(r->player, slot, &stack, &error);
        mc188_item_stack_clear(&stack);
        break;
    }
    case 'k': {
        const int32_t slot = next_int(&cursor), button = next_int(&cursor), mode = next_int(&cursor);
        ok = mc188_player_window_click(r->player, slot, button, mode, capture, r, &error);
        break;
    }
    case 'n': {
        size_t size = 0U;
        char *name = (char *)from_hex(next_word(&cursor), &size);
        ok = mc188_player_rename_item(r->player, name, capture, r, &error);
        free(name);
        break;
    }
    case 'e': ok = mc188_player_enchant(r->player, next_int(&cursor), capture, r, &error); break;
    case 't': ok = mc188_player_select_trade(r->player, next_int(&cursor), capture, r, &error); break;
    case 'b': {
        const int32_t primary = next_int(&cursor);
        ok = mc188_player_choose_beacon(r->player, primary, next_int(&cursor), capture, r, &error);
        break;
    }
    case 'o': ok = mc188_player_open_inventory(r->player, capture, r, &error); break;
    case 'f': ok = mc188_player_show_screen(r->player, (Mc188Screen)next_int(&cursor), capture, r, &error); break;
    case 'x': ok = mc188_player_close_window(r->player, capture, r, &error); break;
    case 'v': {
        Mc188ItemStack stack;
        const int32_t button = next_int(&cursor), mode = next_int(&cursor);
        read_stack(next_word(&cursor), &stack);
        ok = mc188_player_creative_take(r->player, &stack, button, mode, capture, r, &error);
        mc188_item_stack_clear(&stack);
        break;
    }
    case 'u': ok = tick(r, cursor, &error); break;
    case 'B': mc188_world_set_bounds_mode(r->world, MC188_BOUNDS_SHARED); break;
    case 'A': {
        const float yaw = next_float(&cursor);
        mc188_player_look(r->player, yaw, next_float(&cursor));
        break;
    }
    case 'J': {
        Mc188State s;
        mc188_player_state(r->player, &s);
        s.motion_x = s.motion_y = s.motion_z = 0.0;
        s.on_ground = false;
        s.x = next_double(&cursor);
        s.y = next_double(&cursor);
        s.z = next_double(&cursor);
        mc188_player_reset(r->player, &s);
        break;
    }
    case 'L': {
        const int32_t x = next_int(&cursor);
        ok = mc188_world_set_chunk_loaded(r->world, x, next_int(&cursor), true, &error);
        break;
    }
    case 'd':
    case 'W': {
        const int32_t x = next_int(&cursor), y = next_int(&cursor), z = next_int(&cursor), state = next_int(&cursor);
        r->blocks[y - WORLD_Y][z][x] = state;
        if (key[0] == 'd') ok = mc188_world_set_block(r->world, x, y, z, state, &error);
        break;
    }

    case 'D': (void)snprintf(r->breaking, sizeof(r->breaking), "%s", cursor); break;
    case 'U': (void)snprintf(r->using, sizeof(r->using), "%s", cursor); break;
    case 'S': (void)snprintf(r->player_state, sizeof(r->player_state), "%s", cursor); break;
    case 'V': remember(&r->view, cursor); break;
    case 'X': (void)snprintf(r->present, sizeof(r->present), "%s", cursor); break;
    case 'E':
    case 'M': {
        char *end = cursor;
        Entity *entity = find_entity(r, (int32_t)strtol(cursor, &end, 10));
        remember(key[0] == 'E' ? &entity->state : &entity->metadata, cursor);
        break;
    }
    case 'P': {
        cursor[-1] = ' ';
        compare_packets(r, cursor - 1);
        break;
    }
    case 'w':
        r->window = next_int(&cursor);
        r->slot_count = next_int(&cursor);
        for (int32_t i = r->slot_count; i < MAX_SLOTS; i++) remember(&r->slots[i], "-");
        break;
    case 's': {
        const int32_t slot = next_int(&cursor);
        remember(&r->slots[slot], next_word(&cursor));
        break;
    }
    case 'i': {
        const int32_t slot = next_int(&cursor);
        remember(&r->inventory[slot], next_word(&cursor));
        break;
    }
    case 'c': remember(&r->carried, next_word(&cursor)); break;
    case 'q': {
        const int32_t index = next_int(&cursor);
        r->properties[index] = next_int(&cursor);
        break;
    }
    case 'm': {
        const int32_t slot = next_int(&cursor);
        r->animations[slot] = next_int(&cursor);
        break;
    }
    case 'h': r->selected = next_int(&cursor); break;
    case 'z': r->screen = next_int(&cursor); break;
    case 'G': (void)snprintf(r->sign, sizeof(r->sign), "%s", cursor); break;
    case 'y': {
        const int32_t sign_line = next_int(&cursor);
        size_t size = 0U;
        const char *hex = next_word(&cursor);
        unsigned char *text = from_hex(strcmp(hex, "-") == 0 ? "" : hex, &size);
        char *line_text = (char *)calloc(1U, size + 1U);
        if (line_text != NULL && size != 0U) memcpy(line_text, text, size);
        ok = line_text != NULL && mc188_player_set_sign_line(r->player, sign_line, line_text, &error);
        free(line_text);
        free(text);
        break;
    }
    case 'Q': r->request = next_int(&cursor); break;
    case '.': compare_state(r); break;
    default: fail(r, key); break;
    }
    if (!ok) fail(r, mc_error_name(error.code));
}

static bool replay(const char *path)
{
    static char line[MAX_LINE];
    static Replay r;
    gzFile file = strcmp(path, "-") == 0 ? gzdopen(STDIN_FILENO, "rb") : gzopen(path, "rb");
    if (file == NULL) {
        printf("FAIL %s: cannot open\n", path);
        return false;
    }
    r.file = path;
    bool header = false, ended = false;
    while (gzgets(file, line, MAX_LINE) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!header) {
            header = strcmp(line, "mc188inventory 1") == 0;
            if (!header) break;
        } else if (strcmp(line, "end") == 0) {
            ended = true;
        } else {
            run_line(&r, line);
        }
    }
    close_case(&r);
    (void)gzclose(file);
    if (!ended) printf("FAIL %s: not a complete mc188inventory trace\n", path);
    return ended;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static bool replay_directory(const char *path)
{
    DIR *directory = opendir(path);
    if (directory == NULL) {
        printf("FAIL %s: cannot open\n", path);
        return false;
    }
    char *names[256];
    size_t count = 0U;
    for (struct dirent *entry = readdir(directory); entry != NULL; entry = readdir(directory)) {
        if (strstr(entry->d_name, ".trace") == NULL || count == 256U) continue;
        const size_t size = strlen(path) + strlen(entry->d_name) + 2U;
        names[count] = malloc(size);
        if (names[count] == NULL) abort();
        (void)snprintf(names[count++], size, "%s/%s", path, entry->d_name);
    }
    (void)closedir(directory);
    qsort(names, count, sizeof(names[0]), by_name);
    bool ok = count != 0U;
    if (!ok) printf("FAIL %s: no traces\n", path);
    for (size_t i = 0; i < count; i++) {
        ok = replay(names[i]) && ok;
        free(names[i]);
    }
    return ok;
}

/* ---- what no trace shows ---- */

static bool check(bool condition, const char *what)
{
    if (!condition) printf("FAIL unit: %s\n", what);
    return condition;
}

/* The window, its stacks and properties, the hand and the carried stack */
static void describe(const Mc188Player *player, char *text, size_t size)
{
    Mc188WindowInfo info;
    mc188_player_window(player, &info);
    size_t used = (size_t)snprintf(text, size, "%d %s %s %d %d %d %d", (int)info.window_id, info.type, info.title,
        (int)info.slot_count, (int)info.entity_id, (int)mc188_player_selected_slot(player), (int)mc188_player_food(player));
    for (int32_t i = -1; i < info.slot_count && used < size; i++) {
        const Mc188ItemStack *stack = i < 0 ? mc188_player_carried_item(player) : mc188_player_window_slot(player, i);
        if (stack != NULL) {
            used += (size_t)snprintf(text + used, size - used, " %d=%d:%d:%d", (int)i, (int)stack->id, (int)stack->count,
                (int)stack->damage);
        }
    }
    for (int32_t i = 0; i < 12 && used < size; i++) {
        used += (size_t)snprintf(text + used, size - used, " %d", (int)mc188_player_window_property(player, i));
    }
}

/* Every packet cut short, or with a byte too many, is refused and changes
 * nothing; whole it is taken. */
static bool malformed_packets(void)
{
    static const struct { int32_t id; const char *body; } cases[] = {
        {0x2D, "050f6d696e6563726166743a63686573740c7b2274657874223a2261227d1b"}, /* minecraft:chest, 27 slots */
        {0x2F, "05000300010200000a0000030001610000000700"}, /* with a tag */
        {0x2F, "ffffff000102000000"}, /* carried */
        {0x30, "050002000101000000ffff"},
        {0x31, "0500000007"},
        {0x32, "05000700"},
        {0x09, "04"},
        {0x1A, "0000126709"},
        {0x1C, "64a80167010059000600010a7f"},
        {0x20, "640000000111" "67656e657269632e6d61784865616c7468" "4034000000000000" "00"},
        {0x2E, "05"},
    };
    char before[4096], after[4096];
    McError error;
    Replay r;
    memset(&r, 0, sizeof(r));
    open_case(&r, 0);
    bool ok = !r.failed;
    for (size_t i = 0; ok && i < sizeof(cases) / sizeof(cases[0]); i++) {
        size_t size = 0U;
        unsigned char *body = from_hex(cases[i].body, &size), longer[64];
        memcpy(longer, body, size);
        longer[size] = 0U;
        describe(r.player, before, sizeof(before));
        for (size_t cut = 0U; cut <= size + 1U; cut++) {
            if (cut == size) continue;
            unsigned char *exact = malloc(cut == 0U ? 1U : cut); /* a read past it is seen by the sanitizer */
            if (exact == NULL) abort();
            memcpy(exact, longer, cut);
            if (mc188_world_apply_packet(r.world, cases[i].id, exact, cut, &error)
                && mc188_player_apply_packet(r.player, cases[i].id, exact, cut, capture, &r, &error)) {
                printf("FAIL unit: %zu of %zu bytes of packet %02x were taken\n", cut, size, (unsigned)cases[i].id);
                ok = false;
            }
            free(exact);
        }
        describe(r.player, after, sizeof(after));
        ok = check(strcmp(before, after) == 0, "a malformed packet changed the state") && ok;
        if (!mc188_world_apply_packet(r.world, cases[i].id, body, size, &error)
            || !mc188_player_apply_packet(r.player, cases[i].id, body, size, capture, &r, &error)) {
            printf("FAIL unit: good packet %02x was refused\n", (unsigned)cases[i].id);
            ok = false;
        }
        free(body);
    }
    close_case(&r);
    return ok;
}

/* What was planted in a pot goes with the chunk. */
static bool forgotten_pot(void)
{
    static const char *const lines[] = {"L 0 0", "d 5 64 5 2240", "g 0 37:2:0:", "g 3 390:1:0:",
        "J 4014000000000000 4050000000000000 4008000000000000",
        "u 0 0 0 0 0 0 1 0 0 0 0 1 5 64 5 1 4016000000000000 4050200000000000 4016000000000000 -1",
        "u 0 0 0 0 0 0 0 1 0 0 1 1 5 64 5 1 4016000000000000 4050200000000000 4016000000000000 -1"};
    char line[256];
    Replay r;
    memset(&r, 0, sizeof(r));
    open_case(&r, 0);
    for (size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
        (void)snprintf(line, sizeof(line), "%s", lines[i]);
        run_line(&r, line);
    }
    const Mc188ItemStack *stack = mc188_player_inventory_slot(r.player, 0);
    bool ok = check(stack != NULL && stack->count == 1, "the dandelion was not planted");
    ok = check(mc188_player_selected_slot(r.player) == 0, "the pot does not hold the dandelion") && ok;
    static const char *const again[] = {"p 21 000000000000000001000000", "L 0 0", "d 5 64 5 2240",
        "u 0 0 0 0 0 0 0 1 0 0 -1 1 5 64 5 1 4016000000000000 4050200000000000 4016000000000000 -1"};
    for (size_t i = 0; i < sizeof(again) / sizeof(again[0]); i++) {
        (void)snprintf(line, sizeof(line), "%s", again[i]);
        run_line(&r, line);
    }
    ok = check(mc188_player_selected_slot(r.player) == 3, "the pot of a new chunk is not empty") && ok;
    ok = check(!r.failed, "the pot lines failed") && ok;
    close_case(&r);
    return ok;
}

static bool unit_checks(void)
{
    const bool ok = malformed_packets();
    return forgotten_pot() && ok;
}

int main(int argc, char **argv)
{
    bool ok = unit_checks();
    cases_run = cases_failed = operations_run = values_compared = 0;
    if (argc > 1) {
        for (int i = 1; i < argc; i++) ok = replay(argv[i]) && ok;
    } else {
        const char *directory = getenv("MC_TRACE_DIR");
        ok = replay_directory(directory == NULL || *directory == '\0'
            ? "tests/fixtures/inventory188" : directory);
    }
    const char *expect = getenv("MC_TRACE_EXPECT");
    if (expect != NULL && *expect != '\0' && strtol(expect, NULL, 10) != cases_run) {
        printf("FAIL expected %s cases, replayed %ld\n", expect, cases_run);
        ok = false;
    }
    printf("%s medium_188_inventory_test: %ld of %ld cases, %ld operations, %ld values\n",
        ok && cases_failed == 0 ? "PASS" : "FAIL", cases_run - cases_failed, cases_run,
        operations_run, values_compared);
    return ok && cases_failed == 0 ? 0 : 1;
}

#endif
