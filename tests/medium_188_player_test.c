/* Replays what tools/physics188_oracle/src/PlayerOracle.java printed (the
 * format is there): the vanilla 1.8.8 client against api.c, after every packet
 * and tick, bit for bit. Reads a trace, gzipped or not, "-" for stdin. */
#include "api.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define PAYLOAD (1 << 20)
#define LINE (PAYLOAD * 2 + 64)

static char line[LINE];
static char expected[LINE];
static char sent[1 << 16];
static size_t sent_size;
static unsigned char payload[PAYLOAD];
static long steps;

static uint64_t double_bits(double value)
{
    uint64_t bits;
    if (value != value) return UINT64_C(0x7ff8000000000000); /* Java's doubleToLongBits */
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    if (value != value) return UINT32_C(0x7fc00000);
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static float bits_float(const char *text)
{
    const uint32_t bits = (uint32_t)strtoul(text, NULL, 16);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void on_send(void *userdata, int32_t packet_id, const unsigned char *data, size_t size)
{
    (void)userdata;
    int n = snprintf(sent + sent_size, sizeof(sent) - sent_size, "o %x %s", (unsigned)packet_id,
        size == 0U ? "-" : "");
    sent_size += (size_t)n;
    for (size_t i = 0; i < size && sent_size + 4U < sizeof(sent); i++) {
        n = snprintf(sent + sent_size, sizeof(sent) - sent_size, "%02x", data[i]);
        sent_size += (size_t)n;
    }
    sent[sent_size++] = '\n';
    sent[sent_size] = '\0';
}

static bool next_line(gzFile in)
{
    if (gzgets(in, line, sizeof(line)) == NULL) return false;
    line[strcspn(line, "\n")] = '\0';
    return true;
}

static unsigned int digit(char c)
{
    return (unsigned int)(c <= '9' ? c - '0' : c - 'a' + 10);
}

static size_t decode_hex(const char *text)
{
    size_t size = 0;
    if (text[0] == '-') return 0;
    for (; text[0] != '\0' && text[1] != '\0' && size < PAYLOAD; text += 2) {
        payload[size++] = (unsigned char)(digit(text[0]) << 4 | digit(text[1]));
    }
    return size;
}

static size_t describe(const Mc188Player *player, char *out, size_t size)
{
    Mc188State s;
    Mc188PlayerInfo i;
    const Mc188Aabb box = mc188_player_box(player);
    mc188_player_state(player, &s);
    mc188_player_info(player, &i);
    const double wide[12] = {s.x, s.y, s.z, s.motion_x, s.motion_y, s.motion_z, box.min_x,
        box.min_y, box.min_z, box.max_x, box.max_y, box.max_z};
    size_t n = (size_t)snprintf(out, size, "s");
    for (int k = 0; k < 12; k++) {
        n += (size_t)snprintf(out + n, size - n, " %" PRIx64, double_bits(wide[k]));
    }
    n += (size_t)snprintf(out + n, size - n, " %x %x %x %d%d%d%d%d%d%d%d %d %d %d%d%d%d",
        float_bits(s.yaw), float_bits(s.pitch), float_bits(s.fall_distance), s.on_ground,
        s.collided_horizontally, s.collided_vertically, s.sprinting, s.sneaking, s.flying,
        s.in_water, s.in_web, i.entity_id, i.game_mode, i.spectator, i.invulnerable,
        i.allow_flying, i.creative);
    n += (size_t)snprintf(out + n, size - n, " %x %x %x %x %x %d %x %d %d %x %d %d %d %d %d",
        float_bits(i.fly_speed), float_bits(i.walk_speed), float_bits(i.health),
        float_bits(i.max_health), float_bits(i.absorption), i.food, float_bits(i.saturation),
        i.armor, i.air, float_bits(i.xp_progress), i.xp_level, i.xp_total, i.hurt_time,
        i.hurt_resistant_time, i.death_time);
    n += (size_t)snprintf(out + n, size - n, " %u %u %d %d %d %d%d %d\na", i.flags, i.skin_parts,
        i.arrows, i.score, i.potion_color, i.potion_ambient, i.reduced_debug, i.view_entity);
    for (int k = 0; k < MC188_ATTRIBUTES; k++) {
        n += (size_t)snprintf(out + n, size - n, " %" PRIx64,
            double_bits(mc188_player_attribute(player, (Mc188Attribute)k)));
    }
    n += (size_t)snprintf(out + n, size - n, "\nf");
    for (size_t k = 0; k < mc188_player_effect_count(player); k++) {
        Mc188Effect e, same;
        if (!mc188_player_effect_at(player, k, &e) || !mc188_player_effect(player, e.id, &same)
            || e.duration != same.duration) {
            return 0;
        }
        n += (size_t)snprintf(out + n, size - n, " %d,%d,%d,%d%d", e.id, e.amplifier, e.duration,
            e.particles, e.endless);
    }
    n += (size_t)snprintf(out + n, size - n, "\n");
    return n;
}

/* Reads the expected lines up to "." and compares. */
static bool check(gzFile in, const Mc188Player *player, const char *step)
{
    static char actual[sizeof(sent) + 4096];
    size_t n = 0;
    while (next_line(in) && strcmp(line, ".") != 0) {
        n += (size_t)snprintf(expected + n, sizeof(expected) - n, "%s\n", line);
    }
    expected[n] = '\0';
    memcpy(actual, sent, sent_size);
    const size_t described = describe(player, actual + sent_size, sizeof(actual) - sent_size);
    sent_size = 0;
    sent[0] = '\0';
    steps++;
    if (described != 0 && strcmp(actual, expected) == 0) return true;
    fprintf(stderr, "after %.200s\nexpected\n%sactual\n%s", step, expected, actual);
    return false;
}

static bool replay(gzFile in, long *cases, long *failures)
{
    Mc188World *world = NULL;
    Mc188Player *player = NULL;
    char step[256];
    long seed = 0, number = 0;
    bool skip = false, ended = false;
    McError error;
    if (!next_line(in) || strcmp(line, "mc188player 1") != 0) {
        fprintf(stderr, "not a player trace\n");
        return false;
    }
    while (!ended && next_line(in)) {
        (void)snprintf(step, sizeof(step), "%.250s", line);
        if (strncmp(line, "case ", 5) == 0) {
            McUuid uuid;
            char *end = NULL;
            seed = strtol(line + 5, &end, 10);
            (void)decode_hex(end + 1);
            memcpy(uuid.bytes, payload, sizeof(uuid.bytes));
            mc188_player_destroy(player);
            mc188_world_destroy(world);
            world = mc188_world_create(&error);
            player = world == NULL ? NULL : mc188_player_create(world, &error);
            if (player == NULL) return false;
            mc188_player_set_uuid(player, &uuid);
            skip = false;
            number = 0;
            (*cases)++;
            continue;
        }
        if (strncmp(line, "end ", 4) == 0) {
            ended = strtol(line + 4, NULL, 10) == *cases;
            break;
        }
        if (skip) continue;
        bool ok = player != NULL;
        number++;
        const bool compare = line[0] != 'q';
        if (ok && (line[0] == 'p' || line[0] == 'q')) {
            char *body = NULL;
            const int32_t id = (int32_t)strtol(line + 2, &body, 16);
            const size_t size = decode_hex(body + 1);
            ok = mc188_world_apply_packet(world, id, payload, size, &error)
                && mc188_player_apply_packet(player, id, payload, size, on_send, NULL, &error);
        } else if (ok && line[0] == 'v') {
            Mc188ItemStack stack;
            char *item = NULL;
            const int32_t slot = (int32_t)strtol(line + 2, &item, 10);
            mc188_item_stack_init(&stack);
            stack.id = (int32_t)strtol(item, NULL, 10);
            stack.count = 1;
            ok = mc188_player_set_inventory_slot(player, slot, &stack, &error);
        } else if (ok && line[0] == 't') {
            Mc188Input input;
            char *yaw = NULL, *pitch = NULL;
            const long keys = strtol(line + 2, &yaw, 10);
            memset(&input, 0, sizeof(input));
            input.forward = (keys & 1) != 0;
            input.backward = (keys & 2) != 0;
            input.left = (keys & 4) != 0;
            input.right = (keys & 8) != 0;
            input.jump = (keys & 16) != 0;
            input.sneak = (keys & 32) != 0;
            input.sprint = (keys & 64) != 0;
            pitch = strchr(yaw + 1, ' ');
            if (pitch == NULL) return false;
            input.yaw = bits_float(yaw + 1);
            input.pitch = bits_float(pitch + 1);
            ok = mc188_world_tick(world, player, &input, on_send, NULL, &error);
        }
        if (!ok) fprintf(stderr, "%.200s: %s\n", step, mc_error_name(error.code));
        if (!ok || (compare && !check(in, player, step))) {
            fprintf(stderr, "FAIL - case %ld step %ld\n", seed, number);
            (*failures)++;
            skip = true;
        }
    }
    mc188_player_destroy(player);
    mc188_world_destroy(world);
    return ended;
}

static int failed_checks;

static void expect(bool ok, const char *what)
{
    if (ok) return;
    failed_checks++;
    fprintf(stderr, "FAIL %s\n", what);
}

static bool apply(Mc188Player *player, int32_t id, const void *body, size_t size, McError *error)
{
    return mc188_player_apply_packet(player, id, body, size, on_send, NULL, error);
}

/* Malformed packets change nothing; the defaults; what a trace cannot show. */
static void check_errors(void)
{
    static const unsigned char login[] = {0, 0, 0, 7, 0, 0, 2, 20, 7, 'd', 'e', 'f', 'a', 'u',
        'l', 't', 0};
    /* two entries: generic.maxHealth 40, then one with operation 3 */
    static const unsigned char bad_attribute[] = {7, 0, 0, 0, 2,
        17, 'g', 'e', 'n', 'e', 'r', 'i', 'c', '.', 'm', 'a', 'x', 'H', 'e', 'a', 'l', 't', 'h',
        0x40, 0x44, 0, 0, 0, 0, 0, 0, 0,
        1, 'x', 0, 0, 0, 0, 0, 0, 0, 0, 1,
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 3};
    static const unsigned char short_metadata[] = {7, 1 << 5 | 1, 0, 5, 3 << 5 | 6, 0x40};
    static const unsigned char short_velocity[] = {7, 1, 0, 1, 0, 1};
    static const unsigned char effect[] = {7, 24, 0, 100, 0};
    static const unsigned char trailing[] = {7, 0};
    static const unsigned char bad_action[] = {5, 0};
    static const unsigned char helmet[] = {10, 0, 0, 9, 0, 4, 'e', 'n', 'c', 'h', 10, 0, 0, 0, 1,
        2, 0, 2, 'i', 'd', 0, 5, 2, 0, 3, 'l', 'v', 'l', 0, 3, 0, 0};
    McError error;
    Mc188PlayerInfo info;
    Mc188Effect active;
    char before[8192], after[8192];
    Mc188World *world = mc188_world_create(&error);
    Mc188Player *player = world == NULL ? NULL : mc188_player_create(world, &error);
    expect(player != NULL, "create");
    if (player == NULL) return;
    mc188_player_info(player, &info);
    expect(info.health == 20.0F && info.max_health == 20.0F && info.food == 20 && info.air == 300
        && info.saturation == 5.0F, "defaults");
    expect(mc188_world_apply_packet(world, 1, login, sizeof(login), &error)
        && apply(player, 1, login, sizeof(login), &error), "join");
    (void)describe(player, before, sizeof(before));
    for (size_t size = 0; size < sizeof(login); size++) {
        expect(!apply(player, 1, login, size, &error) && error.code != MC_ERROR_NONE, "short S01");
    }
    expect(!apply(player, 0x20, bad_attribute, sizeof(bad_attribute), &error), "operation 3");
    expect(!apply(player, 0x1C, short_metadata, sizeof(short_metadata), &error), "short S1C");
    expect(!apply(player, 0x12, short_velocity, sizeof(short_velocity), &error), "short S12");
    expect(!apply(player, 0x43, trailing, sizeof(trailing), &error)
        && error.code == MC_ERROR_TRAILING_BYTES, "trailing byte");
    expect(!apply(player, 0x38, bad_action, sizeof(bad_action), &error), "S38 action 5");
    expect(!apply(NULL, 0x12, short_velocity, sizeof(short_velocity), &error)
        && error.code == MC_ERROR_INVALID_ARGUMENT, "no player");
    expect(apply(player, 0x1D, effect, sizeof(effect), &error)
        && mc188_player_effect_count(player) == 0U, "an effect that is no Potion");
    expect(apply(player, 0x02, trailing, sizeof(trailing), &error), "a packet of others");
    (void)describe(player, after, sizeof(after));
    expect(strcmp(before, after) == 0, "a malformed packet changes nothing");
    mc188_player_set_effects(player, 2, true);
    expect(mc188_player_effect(player, 8, &active) && active.amplifier == 2
        && mc188_player_effect(player, 15, NULL), "set_effects");
    mc188_player_set_effects(player, -1, false);
    expect(mc188_player_effect_count(player) == 0U, "set_effects clears");
    expect(!mc188_player_effect(NULL, 8, &active) && !mc188_player_effect_at(player, 0, &active)
        && mc188_player_attribute(NULL, MC188_MAX_HEALTH) == 0.0, "getters without a value");

    /* Respiration III: a breath is kept three times out of four. */
    static unsigned char column[12 + 1 + 3 + 12288 + 256];
    size_t at = 8;
    column[at++] = 1; /* full, sections 0 */
    column[at++] = 0;
    column[at++] = 1;
    column[at++] = 0x80 | (12544 & 127);
    column[at++] = 12544 >> 7;
    for (int i = 0; i < 4096; i++) { /* still water on stone */
        column[at++] = i < 256 ? 0x10 : 0x90;
        column[at++] = 0;
    }
    at += 4096 + 256;
    Mc188ItemStack stack;
    mc188_item_stack_init(&stack);
    stack.id = 298;
    stack.count = 1;
    stack.nbt = malloc(sizeof(helmet));
    expect(stack.nbt != NULL && mc188_world_apply_packet(world, 0x21, column, at, &error), "water");
    if (stack.nbt != NULL) memcpy(stack.nbt, helmet, sizeof(helmet));
    stack.nbt_size = sizeof(helmet);
    Mc188State state;
    Mc188Input input;
    memset(&state, 0, sizeof(state));
    memset(&input, 0, sizeof(input));
    state.x = state.z = 8.5;
    state.y = 1.0;
    mc188_player_reset(player, &state);
    expect(mc188_player_set_inventory_slot(player, 39, &stack, &error), "helmet");
    for (int i = 0; i < 200; i++) {
        expect(mc188_player_tick(player, &input, NULL, NULL, &error), "tick");
    }
    mc188_player_info(player, &info);
    expect(info.armor == 1, "armor");
    expect(info.air > 220 && info.air < 280, "Respiration");
    mc188_item_stack_clear(&stack);
    mc188_player_destroy(player);
    mc188_world_destroy(world);
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures/player188/random.trace.gz";
    const char *expect_cases = getenv("MC_TRACE_EXPECT");
    long cases = 0, failures = 0;
    gzFile in = strcmp(path, "-") == 0 ? gzdopen(0, "rb") : gzopen(path, "rb");
    if (in == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        return 1;
    }
    const bool complete = replay(in, &cases, &failures);
    gzclose(in);
    check_errors();
    if (!complete) fprintf(stderr, "FAIL: the trace is cut short\n");
    const bool ok = complete && failures == 0 && failed_checks == 0 && cases > 0
        && (expect_cases == NULL || strtol(expect_cases, NULL, 10) == cases);
    printf("%s medium_188_player_test: %ld of %ld cases, %ld steps compared\n",
        ok ? "PASS" : "FAIL", cases - failures, cases, steps);
    return ok ? 0 : 1;
}
