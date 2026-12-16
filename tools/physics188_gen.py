#!/usr/bin/env python3
"""Regenerates the GENERATED-47 slot of api.c from
schema/derived/188-block-physics.json (tools/physics188_extractor/run.sh).

The slot holds the block class and material enums and two tables indexed by
block id: collision, and aiming. The C switches on the class names, so a class the port does not know
is a compile error (an unhandled enum value), never a silent full cube.

  physics188_gen.py --api-source api.c [--json FILE] [--check]
"""
import argparse
import json
import re
import struct
import sys
from pathlib import Path

DEFAULT_JSON = Path(__file__).resolve().parent.parent / "schema/derived/188-block-physics.json"
BEGIN = "/* ===== MEDIUM GENERATED-47 BEGIN ===== */"
END = "/* ===== MEDIUM GENERATED-47 END ===== */"
FLAGS = ["opaque_material", "blocks_movement", "solid", "liquid", "full_cube",
         "full_block", "normal_cube", "fence", "fence_gate", "pane", "stairs"]


def c_float(value):
    """The shortest C float literal that is exactly this value."""
    if struct.unpack("f", struct.pack("f", value))[0] != value:
        # Float.toString: the decimal is the shortest one for the float.
        value = struct.unpack("f", struct.pack("f", value))[0]
    for digits in range(1, 18):
        text = "%.*g" % (digits, value)
        if struct.unpack("f", struct.pack("f", float(text)))[0] == value:
            break
    if "." not in text and "e" not in text:
        text += ".0"
    return text + "F"


def enum_name(prefix, name):
    return prefix + re.sub(r"(?<=[a-z0-9])(?=[A-Z])", "_", name).upper()


def enum(prefix, title, names):
    lines = ["typedef enum {"]
    lines += ["    %s%s" % (enum_name(prefix, n), "," if i + 1 < len(names) else "")
              for i, n in enumerate(names)]
    lines.append("} %s;" % title)
    return lines


def generate(blocks):
    adds = sorted({b["add"] for b in blocks})
    boxes = sorted({b["box"] for b in blocks})
    bounds = sorted({b["state_bounds"] for b in blocks})
    materials = sorted({b["material"] for b in blocks}, key=lambda m: (m != "air", m))
    out = [BEGIN,
           "/* Vanilla 1.8.8 blocks, from schema/derived/188-block-physics.json by",
           " * tools/physics188_gen.py. Do not edit. */", ""]
    out.append("/* Class whose addCollisionBoxesToList the block runs. */")
    out += enum("MC47_ADD_", "Mc47AddClass", adds) + [""]
    out.append("/* Class whose getCollisionBoundingBox the block runs. */")
    out += enum("MC47_BOX_", "Mc47BoxClass", boxes) + [""]
    out.append("/* Class whose setBlockBoundsBasedOnState the block runs. */")
    out += enum("MC47_SET_", "Mc47SetClass", bounds) + [""]
    out += enum("MC47_MAT_", "Mc47Material", materials) + [""]
    out.append("enum {")
    for i, flag in enumerate(FLAGS):
        out.append("    MC47_IS_%s = 1 << %d%s" % (flag.upper(), i, "," if i + 1 < len(FLAGS) else ""))
    out += ["};", "", "/* By block id. metas: bit n set when id << 4 | n is a registered state. */",
            "static const Mc47Block mc47_blocks[256] = {"]
    for b in sorted(blocks, key=lambda b: b["id"]):
        flags = sum(1 << i for i, flag in enumerate(FLAGS) if b[flag])
        out.append("    [%d] = {0x%04x, 0x%03x, %s, {%s}," % (
            b["id"], b["metas"], flags, c_float(b["slipperiness"]),
            ", ".join(c_float(v) for v in b["bounds"])))
        out.append("        %s, %s, %s, %s}, /* %s */" % (
            enum_name("MC47_MAT_", b["material"]), enum_name("MC47_ADD_", b["add"]),
            enum_name("MC47_BOX_", b["box"]), enum_name("MC47_SET_", b["state_bounds"]),
            b["name"].split(":")[-1]))
    out += ["};", ""]
    checks = sorted({b["check"] for b in blocks})
    traces = sorted({b["trace"] for b in blocks})
    selects = sorted({b["select"] for b in blocks})
    out.append("/* Class whose canCollideCheck the block runs. */")
    out += enum("MC47_CHECK_", "Mc47CheckClass", checks) + [""]
    out.append("/* Class whose collisionRayTrace the block runs. */")
    out += enum("MC47_TRACE_", "Mc47TraceClass", traces) + [""]
    out.append("/* Class whose getSelectedBoundingBox the block runs. */")
    out += enum("MC47_SELECT_", "Mc47SelectClass", selects) + [""]
    out += ["/* By block id. model: BlockStairs.modelBlock, or the block itself. */",
            "static const Mc47Aim mc47_aim[256] = {"]
    for b in sorted(blocks, key=lambda b: b["id"]):
        out.append("    [%d] = {%s, %s, %s, %s, %d}, /* %s */" % (
            b["id"], "true" if b["collidable"] else "false", enum_name("MC47_CHECK_", b["check"]),
            enum_name("MC47_TRACE_", b["trace"]), enum_name("MC47_SELECT_", b["select"]),
            b["model"], b["name"].split(":")[-1]))
    out += ["};", ""] + push_table(blocks) + [END]
    return "\n".join(out)


def push_table(blocks):
    """What a piston asks of a block."""
    out = ["/* What a piston asks of a block, by id. facings: a hexadecimal digit for each",
           " * metadata, the lowest one for 0, with EnumFacing + 1 of the property facing, or 0",
           " * without one. */",
           "typedef struct {",
           "    uint64_t facings;",
           "    float hardness;",
           "    uint8_t mobility; /* getMobilityFlag */",
           "    bool tile_entity; /* ITileEntityProvider */",
           "} Mc47Push;", "",
           "static const Mc47Push mc47_push[256] = {"]
    for b in sorted(blocks, key=lambda b: b["id"]):
        digits = "".join("0" if c == "-" else "%x" % (int(c) + 1) for c in reversed(b["facings"]))
        out.append("    [%d] = {UINT64_C(0x%x), %s, %d, %s}, /* %s */" % (
            b["id"], int(digits, 16), c_float(b["hardness"]), b["mobility"],
            "true" if b["tile_entity"] else "false", b["name"].split(":")[-1]))
    return out + ["};"]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--json", default=str(DEFAULT_JSON))
    ap.add_argument("--api-source", required=True)
    ap.add_argument("--check", action="store_true", help="fail when the slot is out of date")
    args = ap.parse_args()
    with open(args.json, encoding="utf-8") as fh:
        blocks = json.load(fh)
    with open(args.api_source, encoding="utf-8") as fh:
        source = fh.read()
    if source.count(BEGIN) != 1 or source.count(END) != 1:
        sys.exit("%s: expected one GENERATED-47 slot" % args.api_source)
    head, rest = source.split(BEGIN)
    tail = rest.split(END)[1]
    updated = head + generate(blocks) + tail
    if args.check:
        if updated != source:
            sys.exit("%s: GENERATED-47 slot is out of date" % args.api_source)
        return
    with open(args.api_source, "w", encoding="utf-8") as fh:
        fh.write(updated)
    print("regenerated %d blocks" % len(blocks))


if __name__ == "__main__":
    main()
