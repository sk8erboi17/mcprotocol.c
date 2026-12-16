#!/usr/bin/env python3
"""Regenerates the GENERATED-47-LIGHT slot of api.c from
schema/derived/188-light.json (tools/physics188_extractor/light.sh).

  light188_gen.py --api-source api.c [--json FILE] [--check]
"""
import argparse
import json
import re
import sys
from pathlib import Path

DEFAULT_JSON = Path(__file__).resolve().parent.parent / "schema/derived/188-light.json"
BEGIN = "/* ===== MEDIUM GENERATED-47-LIGHT BEGIN ===== */"
END = "/* ===== MEDIUM GENERATED-47-LIGHT END ===== */"


def tile_name(block):
    if not block["provider"]:
        return "MC47_TILE_NONE"
    if not block["tile"]:
        return "MC47_TILE_PISTON"
    name = re.sub(r"(?<=[a-z0-9])(?=[A-Z])", "_", block["tile"][len("TileEntity"):])
    return "MC47_TILE_" + name.upper()


def generate(data):
    blocks = sorted(data["blocks"], key=lambda b: b["id"])
    tiles = sorted({tile_name(b) for b in blocks}, key=lambda n: (n != "MC47_TILE_NONE", n))
    out = [BEGIN,
           "/* Vanilla 1.8.8 light data, block entities and biomes, from",
           " * schema/derived/188-light.json by tools/light188_gen.py. Do not edit. */", ""]
    out.append("/* The class of the block entity a block creates. The one of a moving piston comes")
    out.append(" * from the piston. */")
    out.append("typedef enum {")
    out += ["    %s%s" % (n, "," if i + 1 < len(tiles) else "") for i, n in enumerate(tiles)]
    out += ["} Mc47Tile;", ""]
    out.append("/* By block id: Block.getLightOpacity, Block.getLightValue, Mc47Tile. */")
    out.append("static const uint8_t mc47_light[256][3] = {")
    for b in blocks:
        row = (b["opacity"], b["light"], tile_name(b))
        if row != (0, 0, "MC47_TILE_NONE"):
            out.append("    [%d] = {%d, %d, %s}, /* %s */" % (
                (b["id"],) + row + (b["name"].split(":")[-1],)))
    out += ["};", ""]
    out.append("/* By biome id: whether it is registered, BiomeGenBase.canSpawnLightningBolt (it")
    out.append(" * rains there) and BiomeGenBase.temperature. */")
    out.append("static const struct {")
    out.append("    bool known, rain;")
    out.append("    float temperature;")
    out.append("} mc47_biomes[256] = {")
    for biome in sorted(data["biomes"], key=lambda b: b["id"]):
        out.append("    [%d] = {true, %s, %sF}, /* %s */" % (
            biome["id"], "true" if biome["rain"] else "false", biome["temperature"], biome["name"]))
    out += ["};", END]
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--json", default=str(DEFAULT_JSON))
    ap.add_argument("--api-source", required=True)
    ap.add_argument("--check", action="store_true", help="fail when the slot is out of date")
    args = ap.parse_args()
    with open(args.json, encoding="utf-8") as fh:
        data = json.load(fh)
    with open(args.api_source, encoding="utf-8") as fh:
        source = fh.read()
    if source.count(BEGIN) != 1 or source.count(END) != 1:
        sys.exit("%s: expected one GENERATED-47-LIGHT slot" % args.api_source)
    head, rest = source.split(BEGIN)
    tail = rest.split(END)[1]
    updated = head + generate(data) + tail
    if args.check:
        if updated != source:
            sys.exit("%s: GENERATED-47-LIGHT slot is out of date" % args.api_source)
        return
    with open(args.api_source, "w", encoding="utf-8") as fh:
        fh.write(updated)
    print("regenerated the light data of %d blocks" % len(data["blocks"]))


if __name__ == "__main__":
    main()
