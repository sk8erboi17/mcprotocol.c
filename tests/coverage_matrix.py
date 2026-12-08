#!/usr/bin/env python3
"""Generate a protocol/family coverage matrix from the public C API."""

from __future__ import annotations

import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "build" / "coverage-matrix.md"

PROBE = r'''#include "api.h"
#include <stdio.h>
#include <string.h>
#include <zlib.h>

/* Block 0x123 of one section carries this state in every chunk probe. For
 * 1.7/1.8 it is the normalized (id << 4) | meta value of id 35, meta 14. */
#define PROBE_STATE 574
#define PROBE_INDEX 0x123U

typedef union {
    McChunkEnvelope chunk;
    unsigned char bytes[2048];
} ChunkOutput;

static unsigned char raw[MC_MAX_LEGACY_CHUNK_DATA_SIZE];
static unsigned char packed[MC_MAX_LEGACY_CHUNK_DATA_SIZE + 1024U];
static unsigned char payload[MC_MAX_LEGACY_CHUNK_DATA_SIZE + 2048U];
static unsigned char scratch[MC_MAX_LEGACY_CHUNK_DATA_SIZE];

static const char *status(int protocol, McPacketDirection direction,
    const char *first, const char *second)
{
    int32_t id = mc_packet_id(protocol, MC_STATE_PLAY, direction, first);
    if (id < 0 && second != NULL) {
        id = mc_packet_id(protocol, MC_STATE_PLAY, direction, second);
    }
    if (id < 0) return "N/A";
    const McPacketFamily family = mc_packet_family(protocol, MC_STATE_PLAY,
        direction, id);
    return family != MC_FAMILY_UNKNOWN && mc_packet_decoded_size(family) != 0U
        ? "PASS" : "BLOCKED";
}

/* Probe outcomes: the packet did not decode, it decoded but the section
 * round trip failed, or the known block state was read back. */
enum { PROBE_BLOCKED, PROBE_PARTIAL, PROBE_PASS };

static const char *probe_name(int outcome)
{
    return outcome == PROBE_PASS ? "PASS"
        : outcome == PROBE_PARTIAL ? "PARTIAL" : "BLOCKED";
}

static size_t compress_raw(size_t size)
{
    uLongf packed_size = (uLongf)sizeof(packed);
    return compress2(packed, &packed_size, raw, (uLong)size, Z_BEST_SPEED)
        == Z_OK ? (size_t)packed_size : 0U;
}

/* One ground-up 1.7/1.8 column holding only section 2 (mask 0x0004), with
 * sky light. Returns the uncompressed size. */
static size_t legacy_column(int protocol)
{
    memset(raw, 0, sizeof(raw));
    if (protocol == 47) {
        raw[PROBE_INDEX * 2U] = (unsigned char)(PROBE_STATE & 0xff);
        raw[PROBE_INDEX * 2U + 1U] = (unsigned char)(PROBE_STATE >> 8);
        return 8192U + 2048U + 2048U + 256U;
    }
    raw[PROBE_INDEX] = (unsigned char)(PROBE_STATE >> 4);
    /* Odd block indices use the high metadata nibble. */
    raw[4096U + (PROBE_INDEX >> 1U)] = (unsigned char)((PROBE_STATE & 0xf) << 4);
    return 4096U + 2048U + 2048U + 2048U + 256U;
}

static bool sections_hold_probe(McChunkSectionIterator *iterator, bool legacy)
{
    McChunkSectionView section;
    int32_t state = -1;
    if (!mc_chunk_section_iterator_next(iterator, &section)
        || (legacy && section.section_y != 2U)
        || !mc_chunk_section_block_state(&section, PROBE_INDEX, &state)
        || state != PROBE_STATE
        || !mc_chunk_section_block_state(&section, 0U, &state) || state != 0
        || mc_chunk_section_iterator_next(iterator, &section)) {
        return false;
    }
    /* Legacy columns end with the 256-byte biome tail; nothing may follow. */
    return (!legacy || mc_reader_skip(&iterator->reader, 256U))
        && mc_reader_finish(&iterator->reader);
}

static bool decode_chunk(int protocol, const McPacket *packet,
    McChunkEnvelope *chunk)
{
    ChunkOutput output;
    McPacketFamily family = MC_FAMILY_UNKNOWN;
    McError error;
    const int32_t id = mc_packet_id(protocol, MC_STATE_PLAY,
        MC_PACKET_CLIENTBOUND, "map_chunk");
    if (packet->failed || id < 0
        || mc_decode_packet(protocol, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND, id,
            packet->data, packet->length, MC_DECODE_STRICT, &output,
            sizeof(output), &family, &error) != 0
        || family != MC_FAMILY_MAP_CHUNK) {
        return false;
    }
    *chunk = output.chunk;
    return true;
}

static int legacy_chunk_probe(int protocol)
{
    const size_t size = legacy_column(protocol);
    McPacket packet;
    mc_packet_init(&packet, payload, sizeof(payload));
    mc_packet_i32(&packet, 3);
    mc_packet_i32(&packet, -2);
    mc_packet_bool(&packet, true);
    mc_packet_u16(&packet, 0x0004U);
    if (protocol == 47) {
        mc_packet_buffer_varint(&packet, &(McBytes){raw, size});
    } else {
        const size_t packed_size = compress_raw(size);
        mc_packet_u16(&packet, 0U);
        mc_packet_i32(&packet, (int32_t)packed_size);
        mc_packet_bytes(&packet, packed, packed_size);
    }
    McChunkEnvelope chunk;
    McChunkSectionIterator iterator;
    size_t scratch_size = 0U;
    if (!decode_chunk(protocol, &packet, &chunk)) return PROBE_BLOCKED;
    return mc_chunk_legacy_scratch_size(&chunk, protocol,
            MC_CHUNK_SKY_LIGHT_AUTO, &scratch_size)
        && scratch_size <= sizeof(scratch)
        && mc_chunk_section_iterator_init_legacy(&chunk, protocol,
            MC_CHUNK_SKY_LIGHT_AUTO, scratch, scratch_size, &iterator, NULL)
        && sections_hold_probe(&iterator, true)
        ? PROBE_PASS : PROBE_PARTIAL;
}

/* One 4-bit indirect-palette section: palette {0, PROBE_STATE}, only block
 * PROBE_INDEX uses entry 1. Section-local light precedes 1.14. */
static void put_palette_section(McPacket *section, int protocol)
{
    if (protocol >= 477) mc_packet_u16(section, 1U);
    if (protocol >= 775) mc_packet_u16(section, 0U);
    mc_packet_u8(section, 4U);
    mc_packet_varint(section, 2);
    mc_packet_varint(section, 0);
    mc_packet_varint(section, PROBE_STATE);
    if (protocol < 770) mc_packet_varint(section, 256);
    for (uint32_t word = 0U; word < 256U; ++word) {
        mc_packet_u64(section, word == PROBE_INDEX / 16U
            ? UINT64_C(1) << ((PROBE_INDEX % 16U) * 4U) : UINT64_C(0));
    }
    if (protocol <= 404) {
        static const unsigned char light[4096] = {0};
        mc_packet_bytes(section, light, sizeof(light));
    }
    if (protocol >= 757) {
        mc_packet_u8(section, 0U);
        mc_packet_varint(section, 0);
        if (protocol < 770) mc_packet_varint(section, 0);
    }
}

static int palette_chunk_probe(int protocol)
{
    static const unsigned char named_empty[] = {0x0a, 0x00, 0x00, 0x00};
    static const unsigned char anonymous_empty[] = {0x0a, 0x00};
    unsigned char section_bytes[8192];
    McPacket section;
    mc_packet_init(&section, section_bytes, sizeof(section_bytes));
    put_palette_section(&section, protocol);
    const McBytes data = {section.data, section.length};
    McPacket packet;
    mc_packet_init(&packet, payload, sizeof(payload));
    mc_packet_i32(&packet, 3);
    mc_packet_i32(&packet, -2);
    if (protocol < 757) {
        if (protocol <= 754) {
            mc_packet_bool(&packet, false);
            if (protocol == 735 || protocol == 736) {
                mc_packet_bool(&packet, false);
            }
            mc_packet_varint(&packet, 1);
        } else {
            mc_packet_varint(&packet, 1);
            mc_packet_u64(&packet, 1U);
        }
        if (protocol >= 477) {
            mc_packet_bytes(&packet, named_empty, sizeof(named_empty));
        }
        if (protocol >= 755) mc_packet_varint(&packet, 0);
        mc_packet_buffer_varint(&packet, &data);
        if (protocol >= 110) mc_packet_varint(&packet, 0);
    } else {
        if (protocol >= 770) {
            mc_packet_varint(&packet, 0);
        } else if (protocol >= 764) {
            mc_packet_bytes(&packet, anonymous_empty, sizeof(anonymous_empty));
        } else {
            mc_packet_bytes(&packet, named_empty, sizeof(named_empty));
        }
        mc_packet_buffer_varint(&packet, &data);
        mc_packet_varint(&packet, 0);
        if (protocol <= 762) mc_packet_bool(&packet, false);
        for (int mask = 0; mask < 6; ++mask) mc_packet_varint(&packet, 0);
    }
    McChunkEnvelope chunk;
    McChunkSectionIterator iterator;
    if (section.failed || !decode_chunk(protocol, &packet, &chunk)) {
        return PROBE_BLOCKED;
    }
    return mc_chunk_section_iterator_init(&chunk, protocol, 1U, &iterator)
        && sections_hold_probe(&iterator, false)
        ? PROBE_PASS : PROBE_PARTIAL;
}

static const char *chunk_status(int protocol)
{
    if (mc_packet_id(protocol, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND,
            "map_chunk") < 0) {
        return "N/A";
    }
    return probe_name(protocol < 107
        ? legacy_chunk_probe(protocol) : palette_chunk_probe(protocol));
}

static const char *bulk_status(int protocol)
{
    if (mc_packet_id(protocol, MC_STATE_PLAY, MC_PACKET_CLIENTBOUND,
            "map_chunk_bulk") < 0) {
        return "N/A";
    }
    const size_t size = legacy_column(protocol);
    McPacket packet;
    mc_packet_init(&packet, payload, sizeof(payload));
    if (protocol == 47) {
        mc_packet_bool(&packet, true);
        mc_packet_varint(&packet, 1);
        mc_packet_i32(&packet, 3);
        mc_packet_i32(&packet, -2);
        mc_packet_u16(&packet, 0x0004U);
        mc_packet_bytes(&packet, raw, size);
    } else {
        const size_t packed_size = compress_raw(size);
        mc_packet_i16(&packet, 1);
        mc_packet_i32(&packet, (int32_t)packed_size);
        mc_packet_bool(&packet, true);
        mc_packet_bytes(&packet, packed, packed_size);
        mc_packet_i32(&packet, 3);
        mc_packet_i32(&packet, -2);
        mc_packet_u16(&packet, 0x0004U);
        mc_packet_u16(&packet, 0U);
    }
    McReader reader;
    McChunkBulkPacket bulk;
    McChunkBulkIterator columns;
    McChunkBulkColumn column;
    McChunkSectionIterator sections;
    mc_reader_init_mode(&reader, packet.data, packet.length, MC_DECODE_STRICT,
        NULL);
    if (packet.failed || !mc_reader_map_chunk_bulk(&reader, protocol, &bulk)
        || !mc_reader_finish(&reader)) {
        return probe_name(PROBE_BLOCKED);
    }
    return probe_name(bulk.data_size <= sizeof(scratch)
        && mc_chunk_bulk_iterator_init(&bulk, protocol, scratch,
            sizeof(scratch), &columns, NULL)
        && mc_chunk_bulk_iterator_next(&columns, &column, &sections)
        && column.chunk_x == 3 && column.chunk_z == -2
        && sections_hold_probe(&sections, true)
        && !mc_chunk_bulk_iterator_next(&columns, &column, &sections)
        ? PROBE_PASS : PROBE_PARTIAL);
}

int main(void)
{
    puts("| Protocol | Release | Movement | Input | Attack | Dig | Place | Velocity | Entity move | Block change | Inventory | Chunk envelope | Chunk bulk |");
    puts("|---:|:---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|");
    size_t count = 0U;
    const int *protocols = mc_supported_protocols(&count);
    for (size_t index = 0U; index < count; ++index) {
        const int protocol = protocols[index];
        const char *release = mc_protocol_name(protocol);
        printf("| %d | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |\n",
            protocol, release != NULL ? release : "unknown",
            status(protocol, MC_PACKET_SERVERBOUND, "position_look", NULL),
            status(protocol, MC_PACKET_SERVERBOUND, "player_input", NULL),
            status(protocol, MC_PACKET_SERVERBOUND, "attack", "use_entity"),
            status(protocol, MC_PACKET_SERVERBOUND, "block_dig", NULL),
            status(protocol, MC_PACKET_SERVERBOUND, "block_place", NULL),
            status(protocol, MC_PACKET_CLIENTBOUND, "entity_velocity", NULL),
            status(protocol, MC_PACKET_CLIENTBOUND, "entity_move_look", NULL),
            status(protocol, MC_PACKET_CLIENTBOUND, "block_change", NULL),
            status(protocol, MC_PACKET_CLIENTBOUND, "window_items", NULL),
            chunk_status(protocol), bulk_status(protocol));
    }
    return 0;
}
'''


def main() -> None:
    compiler = shlex.split(os.environ.get("CC", "cc"))
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="mcprotocol-matrix-") as directory:
        temporary = Path(directory)
        source = temporary / "matrix.c"
        executable = temporary / "matrix"
        source.write_text(PROBE, encoding="utf-8")
        subprocess.run(
            [
                *compiler,
                "-std=c11",
                "-O2",
                "-Wall",
                "-Wextra",
                "-Wpedantic",
                "-Wconversion",
                "-Wshadow",
                "-Werror",
                f"-I{ROOT}",
                str(source),
                str(ROOT / "api.c"),
                "-lz",
                "-o",
                str(executable),
            ],
            check=True,
            cwd=ROOT,
        )
        matrix = subprocess.check_output([str(executable)], text=True, cwd=ROOT)
    preamble = (
        "# Protocol coverage matrix\n\n"
        "Generated from the immutable public catalog and typed-dispatch API. "
        "The chunk columns are executed probes, not catalog lookups: for each "
        "protocol the probe builds a small valid packet in that release's "
        "wire format, decodes it in strict mode through the public API, "
        "iterates its sections and reads back a known block state. "
        "`Chunk envelope` uses `mc_decode_packet` plus "
        "`mc_chunk_section_iterator_init` (1.9+, palette sections) or "
        "`mc_chunk_section_iterator_init_legacy` (1.7/1.8 fixed arrays, 1.7 "
        "inflated into caller-owned scratch). `Chunk bulk` uses "
        "`mc_reader_map_chunk_bulk` and `mc_chunk_bulk_iterator_*`; the "
        "packet exists only through 1.8. `PASS` means the round trip "
        "succeeded, `PARTIAL` that the packet decoded but the section "
        "round trip failed, `BLOCKED` that the packet did not decode and "
        "`N/A` that the release has no such packet. Through 1.13.2 the "
        "palette iterator reads every section with its sky-light array "
        "(overworld layout); the 1.7/1.8 iterators take the sky-light "
        "layout explicitly or infer it from the exact data size.\n\n"
    )
    OUTPUT.write_text(preamble + matrix, encoding="utf-8")
    print(f"PASS coverage matrix ({OUTPUT.relative_to(ROOT)})")


if __name__ == "__main__":
    main()
