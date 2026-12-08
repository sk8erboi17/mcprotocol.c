#!/usr/bin/env python3
"""Generate the MEDIUM GENERATED-777 slot of api.c.

The slot is a pure function of two inputs:

* schema/derived/777-block-physics.json, written by
  tools/physics_extractor/run.sh from the Minecraft 26.3 classes, and
* the enums, flag macros and struct layouts of the api.c PROTOTYPES slot,
  which give every name in the JSON its C value.

Usage:
  tools/physics_gen.py [--json PATH] [--api-source api.c]          rewrite the slot
  tools/physics_gen.py [--json PATH] [--api-source api.c] --check  fail if stale

The output is deterministic: the same inputs always give the same bytes,
so --check (run by make generate-check through tools/schema_compiler.py)
needs neither Java nor minecraft-data.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys
from typing import Any, Iterable


ROOT = Path(__file__).resolve().parent.parent
DEFAULT_JSON = ROOT / "schema" / "derived" / "777-block-physics.json"
DEFAULT_API_SOURCE = ROOT / "api.c"

SLOT_BEGIN = "/* ===== MEDIUM GENERATED-777 BEGIN ===== */"
SLOT_END = "/* ===== MEDIUM GENERATED-777 END ===== */"
PROTOTYPES_BEGIN = "/* ===== MEDIUM PROTOTYPES BEGIN ===== */"
PROTOTYPES_END = "/* ===== MEDIUM PROTOTYPES END ===== */"

FORMAT_NAME = "mcprotocol.c block physics"
FORMAT_VERSION = 1
PROTOCOL = 777

# Flags the extractor emits that the PROTOTYPES contract does not define yet.
# The slot defines them itself, above the tables.
EXTRA_BLOCK_FLAGS = {
    "outline_offset": (
        26,
        "getShape is SHAPE.move(state.getOffset(pos)) (FlowerBlock, "
        "BambooStalkBlock, ...); other outlines are not moved",
    ),
}

ITEM_FIELDS = ["name", "flags", "max_damage", "equippable_slot",
               "use_speed_multiplier", "use_can_sprint"]
ENTITY_FIELDS = ["name", "kind", "width", "height", "eye_height", "fixed"]
ATTRIBUTE_FIELDS = ["name", "default", "min", "max"]
EFFECT_FIELDS = ["name"]
BLOCK_FIELDS = ["name", "first_state", "state_count", "default_state"]

FLOAT_TEXT = re.compile(r"-?[0-9]+\.[0-9]+(?:E-?[0-9]+)?\Z")


class NumberText(str):
    """A JSON number kept as its exact source text (Java Float/Double.toString)."""


class GenerationError(ValueError):
    pass


def fail(message: str) -> None:
    raise GenerationError(message)


# --------------------------------------------------------------------------- api.c contract


def marked_region(text: str, begin: str, end: str) -> tuple[int, int]:
    """Return the offsets of the bytes strictly between one begin/end pair."""
    if text.count(begin) != 1 or text.count(end) != 1:
        fail(f"expected exactly one {begin} / {end} marker pair")
    start = text.index(begin) + len(begin)
    stop = text.index(end)
    if stop < start:
        fail(f"misordered {begin} / {end} markers")
    return start, stop


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.DOTALL)
    return re.sub(r"//[^\n]*", " ", text)


class Contract:
    """Names and values the PROTOTYPES slot defines."""

    def __init__(self, api_text: str) -> None:
        start, stop = marked_region(api_text, PROTOTYPES_BEGIN, PROTOTYPES_END)
        self.text = strip_comments(api_text[start:stop])
        self.enums: dict[str, dict[str, int]] = {}
        for body, name in re.findall(r"typedef\s+enum\s*\{(.*?)\}\s*(\w+)\s*;",
                                     self.text, flags=re.DOTALL):
            members: dict[str, int] = {}
            value = -1
            for entry in body.split(","):
                entry = entry.strip()
                if not entry:
                    continue
                match = re.fullmatch(r"(\w+)\s*(?:=\s*(-?(?:0[xX][0-9A-Fa-f]+|[0-9]+))[uU]?)?",
                                     entry)
                if match is None:
                    members = {}
                    break  # symbolic initializers: not an enum the generator reads
                value = int(match.group(2), 0) if match.group(2) else value + 1
                members[match.group(1)] = value
            if members:
                self.enums[name] = members
        self.defines: dict[str, int] = {}
        for name, value in re.findall(r"^\s*#define\s+(MC777_\w+)\s+(.+?)\s*$",
                                      self.text, flags=re.MULTILINE):
            shift = re.fullmatch(r"\(\s*1U\s*<<\s*([0-9]+)\s*\)", value)
            if shift is not None:
                self.defines[name] = 1 << int(shift.group(1))
                continue
            plain = re.fullmatch(r"(0[xX][0-9A-Fa-f]+|[0-9]+)[uU]?", value)
            if plain is not None:
                self.defines[name] = int(plain.group(1), 0)
        self.structs: dict[str, list[str]] = {}
        for body, name in re.findall(r"typedef\s+struct\s*\{([^{}]*)\}\s*(\w+)\s*;",
                                     self.text):
            fields: list[str] = []
            for declaration in body.split(";"):
                declaration = declaration.strip()
                if not declaration:
                    continue
                declaration = re.sub(r"\[[^\]]*\]", "", declaration)
                head = re.match(r"(?:const\s+)?\w+(?:\s*\*)*\s*", declaration)
                if head is None:
                    fail(f"cannot parse struct {name} field {declaration!r}")
                for part in declaration[head.end():].split(","):
                    fields.append(part.strip().lstrip("*").strip())
            self.structs[name] = fields

    def enum(self, enum_name: str, prefix: str, json_name: Any) -> int:
        if not isinstance(json_name, str):
            fail(f"{enum_name}: expected a name, got {json_name!r}")
        members = self.enums.get(enum_name)
        if members is None:
            fail(f"api.c PROTOTYPES has no enum {enum_name}")
        member = prefix + json_name.upper()
        if member not in members:
            fail(f"api.c {enum_name} has no {member} (JSON {json_name!r})")
        return members[member]

    def define(self, name: str) -> int:
        if name not in self.defines:
            fail(f"api.c PROTOTYPES has no #define {name}")
        return self.defines[name]

    def struct(self, name: str) -> list[str]:
        if name not in self.structs:
            fail(f"api.c PROTOTYPES has no struct {name}")
        return self.structs[name]


# --------------------------------------------------------------------------- JSON values


def c_float(value: Any, where: str) -> str:
    """Float field: Java Float.toString text with an F suffix (exact)."""
    if isinstance(value, bool) or not isinstance(value, (int, NumberText)):
        fail(f"{where}: expected a number, got {value!r}")
    text = f"{value}.0" if isinstance(value, int) else str(value)
    if not FLOAT_TEXT.match(text):
        fail(f"{where}: unexpected float text {text!r}")
    return text + "F"


def c_double(value: Any, where: str) -> str:
    """Double value: Java Double.toString text (correctly rounded by C)."""
    if isinstance(value, bool) or not isinstance(value, (int, NumberText)):
        fail(f"{where}: expected a number, got {value!r}")
    text = f"{value}.0" if isinstance(value, int) else str(value)
    if not FLOAT_TEXT.match(text):
        fail(f"{where}: unexpected double text {text!r}")
    return text


def c_int(value: Any, where: str, low: int, high: int) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        fail(f"{where}: expected an integer, got {value!r}")
    if not low <= value <= high:
        fail(f"{where}: {value} outside [{low}, {high}]")
    return value


def expect_fields(data: dict[str, Any], key: str, expected: list[str]) -> None:
    if data.get(key) != expected:
        fail(f"JSON {key} is {data.get(key)!r}, expected {expected!r}")


def rows(data: dict[str, Any], key: str, width: int) -> list[list[Any]]:
    value = data.get(key)
    if not isinstance(value, list):
        fail(f"JSON {key} must be a list")
    for index, row in enumerate(value):
        if not isinstance(row, list) or len(row) != width:
            fail(f"JSON {key}[{index}] must be a list of {width} values")
    return value


def wrap(items: Iterable[str], per_line: int, indent: str = "    ") -> list[str]:
    items = list(items)
    lines = []
    for start in range(0, len(items), per_line):
        chunk = items[start:start + per_line]
        last = start + per_line >= len(items)
        lines.append(indent + ",".join(chunk) + ("" if last else ","))
    return lines


# --------------------------------------------------------------------------- generation


def generate_slot(data: dict[str, Any], contract: Contract) -> str:
    if data.get("format") != FORMAT_NAME or data.get("format_version") != FORMAT_VERSION:
        fail("JSON is not a version 1 mcprotocol.c block physics file")
    if data.get("protocol") != PROTOCOL:
        fail(f"JSON protocol is {data.get('protocol')!r}, expected {PROTOCOL}")
    state_count = contract.define("MC777_BLOCK_STATE_COUNT")
    if data.get("block_state_count") != state_count:
        fail(f"JSON block_state_count differs from MC777_BLOCK_STATE_COUNT {state_count}")

    phys_fields = contract.struct("Mc777BlockPhys")
    if not phys_fields or phys_fields[0] != "block_id":
        fail("Mc777BlockPhys must start with block_id")
    expect_fields(data, "physics_fields", phys_fields[1:])
    expect_fields(data, "blocks_fields", BLOCK_FIELDS)
    expect_fields(data, "items_fields", ITEM_FIELDS)
    expect_fields(data, "entity_types_fields", ENTITY_FIELDS)
    expect_fields(data, "attributes_fields", ATTRIBUTE_FIELDS)
    expect_fields(data, "effects_fields", EFFECT_FIELDS)

    block_flags: dict[str, int] = {}
    for name, value in contract.defines.items():
        if name.startswith("MC777_BP_"):
            block_flags[name[len("MC777_BP_"):].lower()] = value
    for name, (bit, _) in EXTRA_BLOCK_FLAGS.items():
        if name in block_flags or (1 << bit) in block_flags.values():
            fail(f"extra flag {name} (bit {bit}) now collides with the contract")
        block_flags[name] = 1 << bit

    # ---- shapes
    shapes = data.get("shapes")
    if not isinstance(shapes, list) or len(shapes) < 2:
        fail("JSON shapes must hold at least Shapes.empty() and Shapes.block()")
    if len(shapes) > 0xFFFF:
        fail("too many shapes for a uint16_t id")
    shape_ids = {"empty": contract.define("MC777_SHAPE_ID_EMPTY"),
                 "block": contract.define("MC777_SHAPE_ID_BLOCK")}
    coord_pool: list[str] = []
    coord_index: dict[tuple[str, ...], int] = {}
    bit_pool: list[str] = []
    shape_rows: list[str] = []
    kind_values = {"array": contract.define("MC777_SHAPE_KIND_ARRAY"),
                   "cube": contract.define("MC777_SHAPE_KIND_CUBE")}
    for shape_id, shape in enumerate(shapes):
        where = f"shapes[{shape_id}]"
        identity = shape.get("identity")
        if identity in shape_ids:
            if shape_ids[identity] != shape_id:
                fail(f"{where} is {identity} but MC777_SHAPE_ID_{identity.upper()} differs")
        elif identity != "none":
            fail(f"{where}: unknown identity {identity!r}")
        elif shape_id in shape_ids.values():
            fail(f"{where} must be a Shapes singleton")
        kind = shape.get("kind")
        if kind not in kind_values:
            fail(f"{where}: unknown kind {kind!r}")
        sizes = [c_int(v, where + ".size", 0, 255) for v in shape.get("size", [])]
        mins = [c_int(v, where + ".min", 0, 255) for v in shape.get("min", [])]
        maxs = [c_int(v, where + ".max", 0, 255) for v in shape.get("max", [])]
        if len(sizes) != 3 or len(mins) != 3 or len(maxs) != 3:
            fail(f"{where}: size, min and max need three values")
        cells = sizes[0] * sizes[1] * sizes[2]
        words = []
        for text in shape.get("bits", []):
            if not isinstance(text, str) or not re.fullmatch(r"[0-9a-f]{16}", text):
                fail(f"{where}: bad bit word {text!r}")
            words.append(int(text, 16))
        needed = (cells + 63) // 64
        if any(words[needed:]):
            fail(f"{where}: bits beyond the {cells} cells")
        words = (words + [0] * needed)[:needed]
        if cells % 64 and words and words[-1] >> (cells % 64):
            fail(f"{where}: bits beyond the {cells} cells")
        filled = [index for index in range(cells) if words[index // 64] >> (index % 64) & 1]
        if filled:
            plane = sizes[1] * sizes[2]
            points = [(i // plane, i % plane // sizes[2], i % sizes[2]) for i in filled]
            tight_min = [min(p[a] for p in points) for a in range(3)]
            tight_max = [max(p[a] for p in points) + 1 for a in range(3)]
        else:
            tight_min, tight_max = list(sizes), [0, 0, 0]
        if tight_min != mins or tight_max != maxs:
            fail(f"{where}: bounds {mins}/{maxs} do not match the bits")
        if cells > 64:
            bits_field = str(len(bit_pool))
            bit_pool.extend(f"0x{word:016X}U" for word in words)
            inline = "0U"
        else:
            bits_field = "0U"
            inline = f"0x{words[0]:016X}U" if words else "0U"
        parts = []
        coords = []
        for axis_index, axis in enumerate("xyz"):
            spec = shape.get(axis)
            if not isinstance(spec, dict) or len(spec) != 1:
                fail(f"{where}.{axis}: need exactly parts or values")
            if "parts" in spec:
                if c_int(spec["parts"], f"{where}.{axis}", 1, 255) != sizes[axis_index]:
                    fail(f"{where}.{axis}: CubePointRange parts differ from the size")
                parts.append(str(spec["parts"]))
                coords.append("0U")
                continue
            if kind == "cube":
                fail(f"{where}.{axis}: CubeVoxelShape axes are CubePointRange")
            values = spec.get("values")
            if not isinstance(values, list) or len(values) != sizes[axis_index] + 1:
                fail(f"{where}.{axis}: needs size + 1 coordinates")
            key = tuple(c_double(v, f"{where}.{axis}") for v in values)
            if key not in coord_index:
                coord_index[key] = len(coord_pool)
                coord_pool.extend(key)
            parts.append("0")
            coords.append(str(coord_index[key]))
        shape_rows.append(
            "    {" + ",".join([
                str(kind_values[kind]),
                "{" + ",".join(map(str, sizes)) + "}",
                "{" + ",".join(map(str, mins)) + "}",
                "{" + ",".join(map(str, maxs)) + "}",
                "{" + ",".join(parts) + "}",
                "{" + ",".join(coords) + "}",
                bits_field,
                inline,
            ]) + "}")
    if len(coord_pool) > 0xFFFF or len(bit_pool) > 0xFFFF:
        fail("shape pools exceed uint16_t indices")
    if not bit_pool:
        bit_pool.append("0U")
    if not coord_pool:
        coord_pool.append("0.0")

    # ---- per-state physics templates
    physics = rows(data, "physics", len(phys_fields) - 1)
    if len(physics) > 0xFFFF:
        fail("too many physics templates")
    no_direction = contract.define("MC777_NO_DIRECTION")
    template_lines = []
    for index, row in enumerate(physics):
        where = f"physics[{index}]"
        p = dict(zip(phys_fields[1:], row))
        for field in ("collision_shape", "collision_shape_alt", "collision_shape_alt2",
                      "outline_shape", "entity_inside_shape"):
            c_int(p[field], f"{where}.{field}", 0, len(shapes) - 1)
        flags = 0
        if not isinstance(p["flags"], list):
            fail(f"{where}.flags must be a list of names")
        for name in p["flags"]:
            if name not in block_flags:
                fail(f"{where}: unknown flag {name!r}")
            flags |= block_flags[name]
        facing = no_direction if p["facing"] is None else contract.enum(
            "Mc777Direction", "MC777_DIRECTION_", p["facing"])
        formatted = {
            "kind": str(contract.enum("Mc777BlockKind", "MC777_BLOCK_KIND_", p["kind"])),
            "collision_kind": str(contract.enum(
                "Mc777CollisionKind", "MC777_COLLISION_", p["collision_kind"])),
            "entity_inside_kind": str(contract.enum(
                "Mc777EntityInsideKind", "MC777_INSIDE_", p["entity_inside_kind"])),
            "offset_type": str(contract.enum("Mc777OffsetType", "MC777_OFFSET_", p["offset_type"])),
            "flags": f"0x{flags:08X}U",
            "facing": str(facing),
            "fluid": str(contract.enum("Mc777FluidType", "MC777_FLUID_", p["fluid"])),
            "fluid_amount": str(c_int(p["fluid_amount"], where, 0, 8)),
        }
        for field in ("collision_shape", "collision_shape_alt", "collision_shape_alt2",
                      "outline_shape", "entity_inside_shape"):
            formatted[field] = str(p[field])
        for field in ("face_sturdy_full", "face_sturdy_center", "face_sturdy_rigid"):
            formatted[field] = str(c_int(p[field], f"{where}.{field}", 0, 63))
        for field in ("max_horizontal_offset", "max_vertical_offset", "friction",
                      "speed_factor", "jump_factor", "bounce_restitution",
                      "fall_distance_reduction", "fluid_own_height"):
            formatted[field] = c_float(p[field], f"{where}.{field}")
        if set(formatted) != set(phys_fields[1:]):
            fail("the generator does not format exactly the Mc777BlockPhys fields: "
                 f"{sorted(set(phys_fields[1:]) ^ set(formatted))}")
        values = ["b"] + [formatted[field] for field in phys_fields[1:]]
        template_lines.append(f"#define MC777_GEN_P{index}(b) {{{','.join(values)}}}")

    # ---- blocks and states
    blocks = rows(data, "blocks", len(BLOCK_FIELDS))
    if len(blocks) > 0xFFFF:
        fail("too many blocks for a uint16_t block id")
    states = data.get("states")
    if not isinstance(states, list) or len(states) != state_count:
        fail(f"JSON states must hold {state_count} template indices")
    block_names = []
    state_block = [0] * state_count
    next_state = 0
    for block_id, (name, first, count, default) in enumerate(blocks):
        where = f"blocks[{block_id}]"
        if not isinstance(name, str) or not re.fullmatch(r"minecraft:[a-z0-9_./-]+", name):
            fail(f"{where}: bad block name {name!r}")
        if first != next_state:
            fail(f"{where}: states are not contiguous (first {first}, expected {next_state})")
        c_int(count, where, 1, state_count - first)
        c_int(default, where, first, first + count - 1)
        for state in range(first, first + count):
            state_block[state] = block_id
        next_state = first + count
        block_names.append(name)
    if next_state != state_count:
        fail("JSON blocks do not cover every state")
    record_index: dict[tuple[int, int], int] = {}
    records: list[str] = []
    state_records: list[str] = []
    for state, template in enumerate(states):
        c_int(template, f"states[{state}]", 0, len(physics) - 1)
        key = (state_block[state], template)
        if key not in record_index:
            record_index[key] = len(records)
            records.append(f"R({key[0]},{template})")
        state_records.append(str(record_index[key]))
    if len(records) > 0xFFFF:
        fail("too many block records for a uint16_t index")

    # ---- items
    items = rows(data, "items", len(ITEM_FIELDS))
    item_rows = []
    sprint_items = []
    for item_id, (name, item_flags, max_damage, slot, speed, can_sprint) in enumerate(items):
        where = f"items[{item_id}]"
        if not isinstance(name, str) or not isinstance(item_flags, list):
            fail(f"{where}: bad name or flags")
        value = 0
        for flag in item_flags:
            if not isinstance(flag, str):
                fail(f"{where}: bad flag {flag!r}")
            value |= contract.define("MC777_ITEM_" + flag.upper())
        slot_value = -1 if slot is None else contract.enum(
            "Mc777EquipmentSlot", "MC777_SLOT_", slot)
        if not isinstance(can_sprint, bool):
            fail(f"{where}: use_can_sprint must be a boolean")
        if can_sprint:
            sprint_items.append(str(item_id))
        item_rows.append("{" + ",".join([
            f"0x{value:02X}U", str(c_int(max_damage, where, 0, 0x7FFFFFFF)),
            str(slot_value), c_float(speed, where)]) + "}")
    if not sprint_items:
        sprint_items.append("-1")

    # ---- entity types
    entities = rows(data, "entity_types", len(ENTITY_FIELDS))
    entity_rows = []
    for type_id, (name, kind, width, height, eye, fixed) in enumerate(entities):
        where = f"entity_types[{type_id}]"
        if not isinstance(name, str) or not isinstance(fixed, bool):
            fail(f"{where}: bad name or fixed")
        entity_rows.append("{" + ",".join([
            str(contract.enum("Mc777EntityKind", "MC777_ENTITY_KIND_", kind)),
            "{" + ",".join([c_float(width, where), c_float(height, where),
                            c_float(eye, where), "true" if fixed else "false"]) + "}",
        ]) + "}")

    # ---- attributes and effects (modelled subsets, in enum order)
    def modelled(enum_name: str, prefix: str, table_key: str) -> list[tuple[str, int]]:
        names = [row[0] for row in data[table_key]]
        result = []
        members = contract.enums.get(enum_name)
        if members is None:
            fail(f"api.c PROTOTYPES has no enum {enum_name}")
        for member, value in sorted(members.items(), key=lambda kv: kv[1]):
            if member == prefix + "COUNT":
                continue
            if value != len(result):
                fail(f"{enum_name} values must be 0..COUNT-1")
            key = "minecraft:" + member[len(prefix):].lower()
            if key not in names:
                fail(f"{member}: no {key} in JSON {table_key}")
            result.append((key, names.index(key)))
        if members.get(prefix + "COUNT") != len(result):
            fail(f"{enum_name} COUNT mismatch")
        return result

    attributes = rows(data, "attributes", len(ATTRIBUTE_FIELDS))
    effects = rows(data, "effects", len(EFFECT_FIELDS))
    attribute_ids = modelled("Mc777AttributeId", "MC777_ATTR_", "attributes")
    effect_ids = modelled("Mc777EffectId", "MC777_EFFECT_", "effects")
    attribute_by_registry = ["-1"] * len(attributes)
    attribute_rows = []
    for index, (key, registry_id) in enumerate(attribute_ids):
        _, default, low, high = attributes[registry_id]
        where = f"attributes[{registry_id}]"
        attribute_rows.append(
            f'    {{"{key}", {registry_id}, {c_double(default, where)}, '
            f"{c_double(low, where)}, {c_double(high, where)}}}")
        attribute_by_registry[registry_id] = str(index)
    effect_by_registry = ["-1"] * len(effects)
    effect_rows = []
    for index, (key, registry_id) in enumerate(effect_ids):
        effect_rows.append(f'    {{"{key}", {registry_id}}}')
        effect_by_registry[registry_id] = str(index)

    # ---- text
    game_version = data.get("game_version")
    out: list[str] = []
    emit = out.append
    emit("/* Owner: Task 2 (block data extractor, generated 777 tables). */")
    emit("")
    emit("/* Generated by tools/physics_gen.py from schema/derived/777-block-physics.json,")
    emit(f" * which tools/physics_extractor/run.sh extracts from Minecraft {game_version}.")
    emit(" * Do not edit by hand: change the extractor or the generator and rerun them;")
    emit(" * make generate-check fails when this slot differs from the JSON. */")
    emit("")
    emit("/* Mc777BlockPhys.flags bits the PROTOTYPES contract does not define yet. */")
    for name, (bit, comment) in EXTRA_BLOCK_FLAGS.items():
        emit(f"#define MC777_BP_{name.upper()} (1U << {bit}) /* {comment} */")
    emit("")
    emit(f"#define MC777_GEN_BLOCK_COUNT {len(blocks)}")
    emit(f"#define MC777_GEN_RECORD_COUNT {len(records)}")
    emit(f"#define MC777_GEN_SHAPE_COUNT {len(shapes)}")
    emit(f"#define MC777_GEN_ITEM_COUNT {len(items)}")
    emit(f"#define MC777_GEN_ENTITY_TYPE_COUNT {len(entities)}")
    emit(f"#define MC777_GEN_ATTRIBUTE_REGISTRY_COUNT {len(attributes)}")
    emit(f"#define MC777_GEN_EFFECT_REGISTRY_COUNT {len(effects)}")
    emit("")
    emit("/* BuiltInRegistries.BLOCK keys, indexed by block id */")
    emit("static const char *const mc777_gen_block_names[MC777_GEN_BLOCK_COUNT] = {")
    out.extend(wrap((f'"{name}"' for name in block_names), 4))
    emit("};")
    emit("")
    emit("/* One generated VoxelShape: CubeVoxelShape or ArrayVoxelShape over a")
    emit(" * BitSetDiscreteVoxelShape. Coordinate lists are stored resolved: an")
    emit(" * OffsetDoubleList's getDouble(i) is delegate.getDouble(i) + offset, which")
    emit(" * the pool holds as that exact double. */")
    emit("typedef struct {")
    emit("    uint8_t kind;                    /* MC777_SHAPE_KIND_* */")
    emit("    uint8_t size[3];                 /* DiscreteVoxelShape xSize, ySize, zSize */")
    emit("    uint8_t min[3];                  /* BitSetDiscreteVoxelShape xMin, yMin, zMin */")
    emit("    uint8_t max[3];                  /* BitSetDiscreteVoxelShape xMax, yMax, zMax */")
    emit("    uint8_t parts[3];                /* CubePointRange parts, 0 for a coordinate list */")
    emit("    uint16_t coords[3];              /* mc777_gen_shape_coords index when parts == 0 */")
    emit("    uint16_t bits;                   /* mc777_gen_shape_bits index when cells > 64 */")
    emit("    uint64_t inline_bits;            /* BitSet word when cells <= 64 */")
    emit("} Mc777GenShape;")
    emit("")
    emit("/* getCoords(axis) lists of ArrayVoxelShapes (Java Double.toString text) */")
    emit(f"static const double mc777_gen_shape_coords[{len(coord_pool)}] = {{")
    out.extend(wrap(coord_pool, 8))
    emit("};")
    emit("")
    emit("/* BitSetDiscreteVoxelShape.storage words of shapes with more than 64 cells */")
    emit(f"static const uint64_t mc777_gen_shape_bits[{len(bit_pool)}] = {{")
    out.extend(wrap(bit_pool, 4))
    emit("};")
    emit("")
    emit("/* shape id -> VoxelShape; 0 is Shapes.empty(), 1 is Shapes.block() */")
    emit("static const Mc777GenShape mc777_gen_shapes[MC777_GEN_SHAPE_COUNT] = {")
    for index, row in enumerate(shape_rows):
        emit(row + ("," if index + 1 < len(shape_rows) else ""))
    emit("};")
    emit("")
    emit("/* Per-state physics templates in Mc777BlockPhys field order, b = block id:")
    emit(" * " + ", ".join(phys_fields) + ".")
    emit(" * Enum fields hold Mc777BlockKind, Mc777CollisionKind, Mc777EntityInsideKind,")
    emit(" * Mc777OffsetType, Mc777Direction and Mc777FluidType values; flags are MC777_BP_*. */")
    out.extend(template_lines)
    emit("#define R(b, t) MC777_GEN_P##t(b)")
    emit("")
    emit("/* distinct (block, template) records */")
    emit("static const Mc777BlockPhys mc777_gen_block_phys[MC777_GEN_RECORD_COUNT] = {")
    out.extend(wrap(records, 10))
    emit("};")
    emit("")
    emit("#undef R")
    for index in range(len(physics)):
        emit(f"#undef MC777_GEN_P{index}")
    emit("")
    emit("/* Block.BLOCK_STATE_REGISTRY id -> mc777_gen_block_phys index */")
    emit("static const uint16_t mc777_gen_state_record[MC777_BLOCK_STATE_COUNT] = {")
    out.extend(wrap(state_records, 20))
    emit("};")
    emit("")
    emit("/* BuiltInRegistries.ITEM prototypes: flags, max_damage, equippable_slot,")
    emit(" * use_speed_multiplier */")
    emit("static const Mc777ItemPhys mc777_gen_items[MC777_GEN_ITEM_COUNT] = {")
    out.extend(wrap(item_rows, 6))
    emit("};")
    emit("")
    emit("/* items whose default DataComponents.USE_EFFECTS has canSprint, ascending */")
    emit(f"static const int32_t mc777_gen_item_use_can_sprint[{len(sprint_items)}] = {{")
    out.extend(wrap(sprint_items, 10))
    emit("};")
    emit("")
    emit("/* BuiltInRegistries.ENTITY_TYPE: Mc777EntityKind, EntityType.getDimensions() */")
    emit("static const Mc777EntityTypeInfo mc777_gen_entity_types[MC777_GEN_ENTITY_TYPE_COUNT] = {")
    out.extend(wrap(entity_rows, 3))
    emit("};")
    emit("")
    emit("/* Attributes.* in Mc777AttributeId order (RangedAttribute values) */")
    emit("static const Mc777AttributeDef mc777_gen_attributes[MC777_ATTR_COUNT] = {")
    out.append(",\n".join(attribute_rows))
    emit("};")
    emit("")
    emit("/* BuiltInRegistries.ATTRIBUTE id -> Mc777AttributeId, -1 if not modelled */")
    emit("static const int8_t mc777_gen_attribute_by_registry[MC777_GEN_ATTRIBUTE_REGISTRY_COUNT] = {")
    out.extend(wrap(attribute_by_registry, 20))
    emit("};")
    emit("")
    emit("/* MobEffects.* in Mc777EffectId order */")
    emit("static const Mc777EffectDef mc777_gen_effects[MC777_EFFECT_COUNT] = {")
    out.append(",\n".join(effect_rows))
    emit("};")
    emit("")
    emit("/* BuiltInRegistries.MOB_EFFECT id -> Mc777EffectId, -1 if not modelled */")
    emit("static const int8_t mc777_gen_effect_by_registry[MC777_GEN_EFFECT_REGISTRY_COUNT] = {")
    out.extend(wrap(effect_by_registry, 20))
    emit("};")
    emit("")
    out.append(FUNCTIONS)
    return "\n" + "\n".join(out) + "\n"


FUNCTIONS = r"""/* Block.BLOCK_STATE_REGISTRY.byId: per-state physics data, NULL outside [0, MC777_BLOCK_STATE_COUNT) */
static const Mc777BlockPhys *mc777_block_phys(int32_t state_id)
{
    if (state_id < 0 || state_id >= MC777_BLOCK_STATE_COUNT) return NULL;
    return &mc777_gen_block_phys[mc777_gen_state_record[state_id]];
}

/* VoxelShape (CubeVoxelShape/ArrayVoxelShape over BitSetDiscreteVoxelShape) of a generated id; false for an unknown id */
static bool mc777_shape_from_id(uint16_t shape_id, Mc777Shape *out)
{
    const Mc777GenShape *shape;
    int32_t cells;
    int axis;

    if (out == NULL || shape_id >= MC777_GEN_SHAPE_COUNT) return false;
    shape = &mc777_gen_shapes[shape_id];
    memset(out, 0, sizeof(*out));
    out->kind = shape->kind;
    out->id = shape_id;
    out->discrete.x_size = shape->size[0];
    out->discrete.y_size = shape->size[1];
    out->discrete.z_size = shape->size[2];
    out->discrete.x_min = shape->min[0];
    out->discrete.y_min = shape->min[1];
    out->discrete.z_min = shape->min[2];
    out->discrete.x_max = shape->max[0];
    out->discrete.y_max = shape->max[1];
    out->discrete.z_max = shape->max[2];
    cells = out->discrete.x_size * out->discrete.y_size * out->discrete.z_size;
    if (cells > 64) {
        out->discrete.bits = &mc777_gen_shape_bits[shape->bits];
    } else {
        out->discrete.bits = NULL;
        out->discrete.inline_bits = shape->inline_bits;
    }
    for (axis = 0; axis < 3; axis++) {
        out->axes[axis].parts = shape->parts[axis];
        out->axes[axis].values = shape->parts[axis] > 0U
            ? NULL : &mc777_gen_shape_coords[shape->coords[axis]];
        out->axes[axis].offset_count = 0U;
    }
    return true;
}

/* number of generated shapes (ids 0 .. size - 1) */
static uint32_t mc777_shape_table_size(void)
{
    return MC777_GEN_SHAPE_COUNT;
}

/* BuiltInRegistries.BLOCK.getKey(state.getBlock()) ("minecraft:stone"), NULL if invalid */
static const char *mc777_block_name(int32_t state_id)
{
    const Mc777BlockPhys *phys = mc777_block_phys(state_id);

    return phys != NULL ? mc777_gen_block_names[phys->block_id] : NULL;
}

/* BuiltInRegistries.ITEM.byId prototype components, NULL if invalid */
static const Mc777ItemPhys *mc777_item_phys(int32_t item_id)
{
    if (item_id < 0 || item_id >= MC777_GEN_ITEM_COUNT) return NULL;
    return &mc777_gen_items[item_id];
}

/* UseEffects.canSprint of the item's default DataComponents.USE_EFFECTS (LocalPlayer item-use sprint check) */
static bool mc777_item_use_can_sprint(int32_t item_id) MC777_UNUSED;
static bool mc777_item_use_can_sprint(int32_t item_id)
{
    size_t index;

    for (index = 0; index < sizeof(mc777_gen_item_use_can_sprint) / sizeof(mc777_gen_item_use_can_sprint[0]); index++) {
        if (mc777_gen_item_use_can_sprint[index] == item_id) return item_id >= 0;
    }
    return false;
}

/* BuiltInRegistries.ENTITY_TYPE.byId kind and EntityType.getDimensions(), NULL if invalid */
static const Mc777EntityTypeInfo *mc777_entity_type_info(int32_t entity_type_id)
{
    if (entity_type_id < 0 || entity_type_id >= MC777_GEN_ENTITY_TYPE_COUNT) return NULL;
    return &mc777_gen_entity_types[entity_type_id];
}

/* Attributes.* definition (name, registry id, getDefaultValue, RangedAttribute range), NULL if invalid */
static const Mc777AttributeDef *mc777_attribute_def(Mc777AttributeId attribute)
{
    if ((int)attribute < 0 || (int)attribute >= (int)MC777_ATTR_COUNT) return NULL;
    return &mc777_gen_attributes[attribute];
}

/* BuiltInRegistries.ATTRIBUTE id -> Mc777AttributeId, -1 if not modelled */
static int mc777_attribute_from_registry_id(int32_t registry_id)
{
    if (registry_id < 0 || registry_id >= MC777_GEN_ATTRIBUTE_REGISTRY_COUNT) return -1;
    return mc777_gen_attribute_by_registry[registry_id];
}

/* Identifier.parse(name) against the "minecraft" namespace: true when name is key or key's path */
static bool mc777_gen_key_matches(const char *name, const char *key)
{
    static const char ns[] = "minecraft:";

    if (strcmp(name, key) == 0) return true;
    return strncmp(key, ns, sizeof(ns) - 1U) == 0 && strcmp(name, key + sizeof(ns) - 1U) == 0;
}

/* Attributes key ("minecraft:gravity" or "gravity") -> Mc777AttributeId, -1 if not modelled */
static int mc777_attribute_from_name(const char *name)
{
    int index;

    if (name == NULL) return -1;
    for (index = 0; index < (int)MC777_ATTR_COUNT; index++) {
        if (mc777_gen_key_matches(name, mc777_gen_attributes[index].name)) return index;
    }
    return -1;
}

/* MobEffects.* definition (name, registry id), NULL if invalid */
static const Mc777EffectDef *mc777_effect_def(Mc777EffectId effect)
{
    if ((int)effect < 0 || (int)effect >= (int)MC777_EFFECT_COUNT) return NULL;
    return &mc777_gen_effects[effect];
}

/* BuiltInRegistries.MOB_EFFECT id -> Mc777EffectId, -1 if not modelled */
static int mc777_effect_from_registry_id(int32_t registry_id)
{
    if (registry_id < 0 || registry_id >= MC777_GEN_EFFECT_REGISTRY_COUNT) return -1;
    return mc777_gen_effect_by_registry[registry_id];
}

/* MobEffects key ("minecraft:speed" or "speed") -> Mc777EffectId, -1 if not modelled */
static int mc777_effect_from_name(const char *name)
{
    int index;

    if (name == NULL) return -1;
    for (index = 0; index < (int)MC777_EFFECT_COUNT; index++) {
        if (mc777_gen_key_matches(name, mc777_gen_effects[index].name)) return index;
    }
    return -1;
}
"""


# --------------------------------------------------------------------------- entry points


def load_json(path: Path) -> dict[str, Any]:
    data = json.loads(path.read_text(encoding="utf-8"), parse_float=NumberText)
    if not isinstance(data, dict):
        fail(f"{path}: top level must be an object")
    return data


def updated_source(api_text: str, data: dict[str, Any]) -> str:
    """Return api.c text with the GENERATED-777 slot regenerated."""
    start, stop = marked_region(api_text, SLOT_BEGIN, SLOT_END)
    slot = generate_slot(data, Contract(api_text))
    return api_text[:start] + slot + api_text[stop:]


def has_slot(api_text: str) -> bool:
    return SLOT_BEGIN in api_text or SLOT_END in api_text


def sync(api_source: Path, json_path: Path, check: bool) -> bool:
    """Rewrite (or, with check, verify) the slot; returns True when it changed or is stale."""
    current = api_source.read_text(encoding="utf-8")
    expected = updated_source(current, load_json(json_path))
    if expected == current:
        return False
    if check:
        fail(f"{api_source}: MEDIUM GENERATED-777 slot is stale; run tools/physics_gen.py")
    api_source.write_text(expected, encoding="utf-8")
    return True


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--json", type=Path, default=DEFAULT_JSON)
    parser.add_argument("--api-source", type=Path, default=DEFAULT_API_SOURCE)
    parser.add_argument("--check", action="store_true",
                        help="fail instead of writing when the slot is stale")
    args = parser.parse_args(argv)
    changed = sync(args.api_source.expanduser().resolve(),
                   args.json.expanduser().resolve(), args.check)
    if args.check:
        print("verified MEDIUM GENERATED-777 slot")
    elif changed:
        print(f"updated MEDIUM GENERATED-777 slot in {args.api_source}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, GenerationError, json.JSONDecodeError) as error:
        print(f"error: {error}", file=sys.stderr)
        raise SystemExit(1)
