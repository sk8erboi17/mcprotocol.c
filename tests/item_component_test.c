/* Every item data component of 26.3 (protocol 777) decodes.
 *
 * tests/fixtures/components/26.3.tsv holds, per registered component type, a
 * real clientbound set_equipment payload (a stack with that single component)
 * written by the vanilla 26.3 codecs (tools/component_oracle). The item stack
 * decoder shared by set_equipment, set_slot, window_items and the rest must
 * accept each one and consume exactly the bytes of the stack. */
#include "api.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROTOCOL 777
#define SET_EQUIPMENT_ID 104
#define COMPONENT_TYPES 122

static int failures;

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

int main(void)
{
    FILE *file = fopen("tests/fixtures/components/26.3.tsv", "r");
    if (file == NULL) {
        fprintf(stderr, "item_component_test: fixture missing\n");
        return 1;
    }
    static bool seen[COMPONENT_TYPES];
    char line[8192];
    int checked = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        if (line[0] == '#') continue;
        int type = 0;
        char name[64];
        char status[16];
        char packet[7000];
        if (sscanf(line, "%d %63s %15s %6999s", &type, name, status, packet) != 4
            || type < 0 || type >= COMPONENT_TYPES) {
            fprintf(stderr, "item_component_test: bad line: %s", line);
            return 1;
        }
        if (strcmp(status, "ok") != 0) {
            fprintf(stderr, "FAIL %d %s: fixture has no sample (%s)\n",
                type, name, status);
            failures++;
            continue;
        }
        char *colon = strchr(packet, ':');
        if (colon == NULL || atoi(packet) != SET_EQUIPMENT_ID) {
            fprintf(stderr, "FAIL %d %s: not a set_equipment packet\n",
                type, name);
            failures++;
            continue;
        }
        static unsigned char body[3500];
        size_t size = 0;
        for (const char *p = colon + 1; p[0] != '\0' && p[1] != '\0'; p += 2) {
            const int hi = hex_value(p[0]);
            const int lo = hex_value(p[1]);
            if (hi < 0 || lo < 0 || size >= sizeof(body)) break;
            body[size++] = (unsigned char)(hi * 16 + lo);
        }
        McReader reader;
        McEntityEquipment equipment;
        mc_reader_init_mode(&reader, body, size, MC_DECODE_STRICT, NULL);
        bool ok = mc_reader_entity_equipment(&reader, PROTOCOL, &equipment);
        if (!ok || reader.offset != size || equipment.entity_id != 5
            || equipment.entry_count != 1U) {
            fprintf(stderr,
                "FAIL %d %s: set_equipment decode ok=%d offset=%zu of %zu\n",
                type, name, ok, reader.offset, size);
            failures++;
        }
        seen[type] = true;
        checked++;
    }
    fclose(file);
    for (int i = 0; i < COMPONENT_TYPES; i++) {
        if (!seen[i]) {
            fprintf(stderr, "FAIL component %d absent from the fixture\n", i);
            failures++;
        }
    }
    printf("item_component_test: %d components checked, %d failures\n",
        checked, failures);
    return failures == 0 ? 0 : 1;
}
