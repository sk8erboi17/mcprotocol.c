#!/usr/bin/env python3
"""Regenerates the GENERATED-188 slot of render.m from
schema/derived/188-render.json (tools/render188_gen/run.sh).

The slot holds the block, biome and item tables of the 1.8.8 renderer. The C
switches on the class names that override a Block method, so a class the port
does not know is a compile error.

  render188_gen.py --source render.m [--json FILE] [--check]
"""
import argparse
import json
import re
import sys
from pathlib import Path

DEFAULT_JSON = Path(__file__).resolve().parent.parent / "schema/derived/188-render.json"
BEGIN = "/* ===== HIGH GENERATED-188 BEGIN ===== */"
END = "/* ===== HIGH GENERATED-188 END ===== */"
FLAGS = ["opaque", "full_cube", "full_block", "normal", "normal_cube", "visually_opaque", "translucent",
         "neighbor_light", "solid", "blocks_movement", "mat_opaque", "power", "burns"]
CLASSES = ["BlockFence", "BlockFenceGate", "BlockStairs", "BlockSlab", "BlockPane", "BlockLiquid"]
LAYERS = {"Solid": "HM_SOLID", "Mipped Cutout": "HM_CUTOUT", "Cutout": "HM_CUTOUT", "Translucent": "HM_TRANSLUCENT"}
ARMOR = ["leather", "chainmail", "iron", "gold", "diamond"]


def enum_name(prefix, name):
    return prefix + re.sub(r"(?<=[a-z0-9])(?=[A-Z])", "_", name).upper()


def enum(prefix, names):
    return ["enum {"] + ["    %s," % enum_name(prefix, n) for n in names] + ["};"]


def quote(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def number(value):
    text = "%.9g" % value
    return text + ("f" if "." in text or "e" in text else ".0f")


def state_props(block, index):
    """The property values of a mixed-radix state index."""
    out = {}
    for name, values in reversed(block["props"]):
        out[name] = values[index % len(values)]
        index //= len(values)
    return dict(sorted(out.items()))


def model_rule(block):
    """(file, variant) such that every state of the block gets its vanilla
    model location, or the explicit list when a StateMapper has its own code."""
    models = {int(k): v for k, v in block["models"].items()}
    if not models:
        return None, None
    used = set()
    for text in models.values():
        variant = text.split("#", 1)[1]
        if variant != "normal":
            used |= {p.split("=")[0] for p in variant.split(",") if "=" in p}
    names = [p[0] for p in block["props"]]
    first = next(iter(models.values())).split("#")[0]
    files = [first] + ["{%s}" % n + suffix for n in names for suffix in
                       {v.split("#")[0][len(state_props(block, k)[n]):] for k, v in models.items()
                        if v.startswith(state_props(block, k)[n])}]
    for file in sorted(files, key=lambda f: ("{" in f, f)):
        for key, text in models.items():
            props = state_props(block, key)
            name = re.sub(r"\{(\w+)\}", lambda m: props[m.group(1)], file)
            variant = ",".join("%s=%s" % p for p in props.items() if p[0] in used) or "normal"
            if text != name + "#" + variant:
                break
        else:
            return file, ",".join(sorted(used))
    return "", "|".join("%d:%s" % (k, v) for k, v in models.items())


def models(items):
    """The entity models: parts with the pose they rest in, and their boxes."""
    boxes, parts, heads = [], [], []
    for m in items:
        heads.append("    {%s, %d, %d}," % (quote(m["name"]), len(parts), len(m["parts"])))
        for p in m["parts"]:
            parts.append("    {%s, %d, %d, %d, {%s}, {%s}, %d, %d, %d}," % (
                quote(p["name"]), p["parent"], p["tex"][0], p["tex"][1], ", ".join(number(v) for v in p["at"]),
                ", ".join(number(v) for v in p["rot"]), p["show"], len(boxes), len(p["boxes"])))
            boxes += ["    {%d, %d, %s, %s, %s, %d, %d, %d, %s, %d}," % (
                b[0], b[1], number(b[2]), number(b[3]), number(b[4]), b[5], b[6], b[7], number(round(b[8], 4)), b[9]) for b in p["boxes"]]
    return ["/* net.minecraft.client.model: parent is an index inside the model, -1 for a part drawn by itself. */",
            "typedef struct { int16_t tu, tv; float x, y, z; int16_t w, h, d; float grow; uint8_t mirror; } R188Box;",
            "typedef struct { const char *name; int8_t parent; int16_t tw, th; float at[3], rot[3]; uint8_t show; int16_t box, nbox; } R188Part;",
            "typedef struct { const char *name; int16_t part, nparts; } R188Skeleton;",
            "static const R188Box R188_MODEL_BOXES[] = {"] + boxes + ["};",
            "static const R188Part R188_PARTS[] = {"] + parts + ["};",
            "static const R188Skeleton R188_SKELETONS[] = {"] + heads + ["};"]


def generate(data):
    blocks, biomes, items = data["blocks"], data["biomes"], data["items"]
    out = [BEGIN,
           "/* Vanilla 1.8.8 blocks, biomes and items as its renderer sees them, from",
           " * schema/derived/188-render.json by tools/render188_gen.py. Do not edit. */"]
    for prefix, key in (("R188_MAT_", "material"), ("R188_SIDE_", "side"), ("R188_ACT_", "actual"),
                        ("R188_TINT_", "tint"), ("R188_SOUND_", "sound")):
        names = sorted({b[key] for b in blocks}, key=lambda n: (n not in ("air", "Block"), n))
        out += enum(prefix, names)
    out += ["enum {"] + ["    %s = 1 << %d," % (enum_name("R188_", f), i) for i, f in enumerate(FLAGS)]
    out += ["    %s = 1 << %d," % (enum_name("R188_IS_", c[5:]), i + len(FLAGS)) for i, c in enumerate(CLASSES)]
    out += ["    R188_MIPPED = 1 << %d" % (len(FLAGS) + len(CLASSES)), "};"]
    out += ["enum { R188_OFFSET_NONE, R188_OFFSET_XZ, R188_OFFSET_XYZ };",
            "enum { R188_GRASS_PLAIN, R188_GRASS_SWAMP, R188_GRASS_ROOFED, R188_GRASS_MESA };",
            "enum { R188_USE_NONE, R188_USE_EAT, R188_USE_DRINK, R188_USE_BLOCK, R188_USE_BOW };",
            "",
            "/* props: \"name:value,value;...\". meta: the state of each metadata as a mixed radix index over",
            " * props (last property fastest), -1 when the registry has none. file/vars: the StateMap rule, or with an",
            " * empty file the whole table \"index:file#variant|...\". */",
            "typedef struct {",
            "    const char *name, *props, *file, *vars;",
            "    int16_t meta[16], dflt;",
            "    uint32_t flags;",
            "    int8_t render, layer;",
            "    uint8_t light, opacity, material, side, actual, tint, offset, sound;",
            "    float ao, bounds[6];",
            "    uint8_t box[16];     /* into R188_BOXES */",
            "} R188Block;", "",
            "static const R188Block R188_BLOCKS[256] = {"]
    boxes = [[0.0, 0.0, 0.0, 1.0, 1.0, 1.0]]
    for b in blocks:
        boxes += [m for m in map(list, sorted(set(map(tuple, b["meta_bounds"])))) if m not in boxes]
        file, variant = model_rule(b)
        props = ";".join("%s:%s" % (n, ",".join(v)) for n, v in b["props"])
        flags = ["R188_%s" % f.upper() for f in FLAGS if b[f]]
        flags += [enum_name("R188_IS_", c[5:]) for c in CLASSES if c in b["class"]]
        flags += ["R188_MIPPED"] if b["layer"] == "Mipped Cutout" else []
        out.append("    [%d] = {%s, %s, %s, %s," % (b["id"], quote(b["name"][10:]), quote(props),
                                                   "NULL" if file is None else quote(file),
                                                   "NULL" if variant is None else quote(variant)))
        out.append("        {%s}, %d," % (", ".join(str(m) for m in b["metas"]), b["default"]))
        out.append("        %s," % (" | ".join(flags) or "0"))
        out.append("        %d, %s, %d, %d, %s, %s, %s, %s, R188_OFFSET_%s, %s, %s, {%s}, {%s}}," % (
            b["render"], LAYERS[b["layer"]], b["light"], b["opacity"], enum_name("R188_MAT_", b["material"]),
            enum_name("R188_SIDE_", b["side"]), enum_name("R188_ACT_", b["actual"]), enum_name("R188_TINT_", b["tint"]),
            b["offset"], enum_name("R188_SOUND_", b["sound"]), number(b["ao"]),
            ", ".join(number(v) for v in b["bounds"]), ", ".join(str(boxes.index(m)) for m in b["meta_bounds"])))
    out += ["};", "", "/* Block.setBlockBoundsBasedOnState of a block alone in the world, by R188Block.box[metadata] */",
            "static const float R188_BOXES[][6] = {"] + ["    {%s}," % ", ".join(number(v) for v in m) for m in boxes]
    out += ["};", "",
            "typedef struct { const char *name; float temp, rain, tint_temp, tint_rain; uint32_t water; uint8_t grass, present, rains, snows; } R188Biome;",
            "static const R188Biome R188_BIOMES[256] = {"]
    for b in biomes:
        out.append("    [%d] = {%s, %s, %s, %s, %s, 0x%06XU, R188_GRASS_%s, 1, %d, %d}," % (
            b["id"], quote(b["name"]), number(b["temperature"]), number(b["rainfall"]), number(b["tint_temperature"]),
            number(b["tint_rainfall"]), b["water"], b["grass"].upper(), b["rain"], b["snow"]))
    out += ["};", "",
            "/* models: \"damage:model|...\". lang: the unlocalized name, or one per damage value. color: the tint of",
            " * layer 0 per damage value; 0x010203 is grass and 0x040506 foliage of the default climate. */",
            "typedef struct {",
            "    const char *name, *models, *lang, *colors;",
            "    int16_t id, block, max_damage;",
            "    uint8_t stack, subtypes, full3d, rotate, use, rarity;",
            "    int8_t armor, armor_mat;",
            "    int32_t use_ticks;",
            "} R188Item;",
            "static const R188Item R188_ITEMS[] = {"]
    rarity = ["COMMON", "UNCOMMON", "RARE", "EPIC"]
    for i in items:
        names, colors = i["names"], ["%06X" % c for c in i["colors"]]
        out.append("    {%s, %s, %s, %s, %d, %d, %d, %d, %d, %d, %d, R188_USE_%s, %d, %d, %d, %d}," % (
            quote(i["name"][10:]), quote("|".join("%s:%s" % m for m in i["models"].items())),
            quote(names[0] if len(set(names)) == 1 else "|".join(names)),
            quote("" if set(colors) == {"FFFFFF"} else colors[0] if len(set(colors)) == 1 else "|".join(colors)),
            i["id"], i["block"], i["damage"], i["stack"], i["subtypes"], i["full3d"], i["rotate"], i["action"],
            rarity.index(i["rarity"]), i["armor"][0] if "armor" in i else -1,
            ARMOR.index(i["armor"][1]) if "armor" in i else -1, i["use"]))
    out += ["};", ""]
    out += models(data["models"])
    out += [END]
    return "\n".join(out)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--json", default=DEFAULT_JSON, type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    text = args.source.read_text()
    start, end = text.find(BEGIN), text.find(END)
    if start < 0 or end < start:
        sys.exit("%s: no GENERATED-188 slot" % args.source)
    slot = generate(json.loads(args.json.read_text()))
    updated = text[:start] + slot + text[end + len(END):]
    if args.check:
        if updated != text:
            sys.exit("%s: GENERATED-188 is stale, run tools/render188_gen.py" % args.source)
        print("%s: GENERATED-188 up to date" % args.source)
        return
    if updated != text:
        args.source.write_text(updated)


if __name__ == "__main__":
    main()
