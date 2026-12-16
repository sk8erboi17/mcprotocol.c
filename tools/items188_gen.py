#!/usr/bin/env python3
"""Regenerates the GENERATED-47-ITEM slot of api.c from
schema/derived/188-items.json (tools/items188_extractor/run.sh).

The slot holds the item, recipe, enchantment and banner tables and the
hand-related data of the blocks. Behaviour that is code in vanilla is named by
the class that declares it: the C switches on those enums without a default, so
a class the port does not know is a compile error.

  items188_gen.py --api-source api.c [--json FILE] [--check]
"""
import argparse
import json
import sys
from pathlib import Path

from physics188_gen import c_float, enum, enum_name

DEFAULT_JSON = Path(__file__).resolve().parent.parent / "schema/derived/188-items.json"
BEGIN = "/* ===== MEDIUM GENERATED-47-ITEM BEGIN ===== */"
END = "/* ===== MEDIUM GENERATED-47-ITEM END ===== */"

# Item ids are 1..431, then the records from 2256.
LOW_IDS = 432
RECORDS = 2256

ITEM_FLAGS = ["subtypes", "damageable", "leather", "horse_armor", "fuel", "always_edible",
              "wolf_food"]
ITEM_CLASSES = [("use", "MC47_USE_", "Mc47UseClass", "onItemUse"),
                ("right_click", "MC47_RIGHT_", "Mc47RightClass", "onItemRightClick"),
                ("finish", "MC47_FINISH_", "Mc47FinishClass", "onItemUseFinish"),
                ("block_destroyed", "MC47_DUG_", "Mc47DugClass", "onBlockDestroyed"),
                ("hit", "MC47_HIT_", "Mc47HitClass", "hitEntity"),
                ("interact", "MC47_INTERACT_", "Mc47InteractClass", "itemInteractionForEntity")]
BLOCK_FLAGS = ["tool_not_required", "replaceable_material", "opaque_cube", "burns"]
BLOCK_CLASSES = [("clicked", "MC47_CLICKED_", "Mc47ClickedClass", "onBlockClicked"),
                 ("activated", "MC47_ACTIVATED_", "Mc47ActivatedClass", "onBlockActivated"),
                 ("placed", "MC47_PLACED_", "Mc47PlacedClass", "onBlockPlaced"),
                 ("placed_by", "MC47_BY_", "Mc47PlacedByClass", "onBlockPlacedBy"),
                 ("place_at", "MC47_AT_", "Mc47PlaceAtClass", "canPlaceBlockAt"),
                 ("place_side", "MC47_SIDE_", "Mc47PlaceSideClass", "canPlaceBlockOnSide")]
RECIPES = ["ShapedRecipes", "ShapelessRecipes", "RecipesArmorDyes", "RecipeFireworks", "RecipeAddPattern",
           "RecipeBookCloning", "RecipesMapCloning", "RecipesMapExtending", "RecipeRepairItem",
           "RecipeDuplicatePattern"]


def class_enums(rows, classes, first):
    out = []
    for key, prefix, title, method in classes:
        names = sorted({r[key] for r in rows}, key=lambda n: (n != first, n))
        out.append("/* Class whose %s runs. */" % method)
        out += enum(prefix, title, names) + [""]
    return out


def flag_enum(prefix, flags):
    return ["enum {"] + ["    %s%s = 0x%x%s" % (prefix, f.upper(), 1 << i, "," if i + 1 < len(flags) else "")
                         for i, f in enumerate(flags)] + ["};", ""]


def flag_bits(row, flags):
    return "0x%02x" % sum(1 << i for i, f in enumerate(flags) if row[f])


def numbers(values, per_line=24):
    return ["    " + ", ".join(str(v) for v in values[i:i + per_line]) + ("," if i + per_line < len(values) else "")
            for i in range(0, len(values), per_line)]


def placed_metas(items):
    """The distinct rows of "placed", and the row of each item."""
    rows, index = [([0] * 16, False)], {}
    for i in items:
        placed = i["placed"]
        if not placed:
            continue
        low = placed[:16]
        if all(m == low[d & 15] for d, m in enumerate(placed)):
            row = (low, any(m != low[0] for m in low))
        elif all(m == low[0] for m in placed[16:]):
            row = (low, False)
        else:
            raise SystemExit("no rule for the metadata of %s" % i["name"])
        if row not in rows:
            rows.append(row)
        index[i["id"]] = rows.index(row)
    return rows, index


def generate(data):
    items, blocks = data["items"], data["blocks"]
    out = [BEGIN,
           "/* Vanilla 1.8.8 items, recipes and hand-related block data, from",
           " * schema/derived/188-items.json by tools/items188_gen.py. Do not edit. */", ""]

    # Items
    out += class_enums(items, ITEM_CLASSES, "Item")
    out += enum("MC47_ACTION_", "Mc47UseAction", ["None"] + sorted(
        {i["action"].capitalize() for i in items} - {"None"})) + [""]
    metas, meta_row = placed_metas(items)
    out += ["/* The metadata ItemBlock gives its block, by the damage of the stack; 255",
            " * where vanilla crashes. A damage above 15 counts as 0, or as its low four",
            " * bits when the second part says so. */",
            "static const struct { uint8_t meta[16]; bool wraps; } mc47_placed_metas[%d] = {" % len(metas)]
    out += ["    {{%s}, %s}%s" % (", ".join(str(m & 255) for m in row), "true" if wraps else "false",
                                  "," if n + 1 < len(metas) else "") for n, (row, wraps) in enumerate(metas)]
    out += ["};", ""]
    out += flag_enum("MC47_ITEM_", ITEM_FLAGS)

    speeds = sorted({s for p in data["dig"] for s in p.values()} | {1.0})
    out += ["/* Item.getStrVsBlock: an index into mc47_dig_speeds for each block id. */",
            "static const float mc47_dig_speeds[%d] = {%s};" % (
                len(speeds), ", ".join(c_float(s) for s in speeds)),
            "static const uint8_t mc47_dig[%d][256] = {" % len(data["dig"])]
    for n, pattern in enumerate(data["dig"]):
        row = [speeds.index(pattern.get(str(b), 1.0)) for b in range(256)]
        out += ["    {"] + ["    " + line for line in numbers(row, 32)] + ["    }%s" % (
            "," if n + 1 < len(data["dig"]) else "")]
    out += ["};", "", "/* Item.canHarvestBlock: one bit for each block id. */",
            "static const uint8_t mc47_harvest[%d][32] = {" % len(data["harvest"])]
    for n, ids in enumerate(data["harvest"]):
        row = [sum(1 << bit for bit in range(8) if byte * 8 + bit in ids) for byte in range(32)]
        out += ["    {" + ", ".join("0x%02x" % v for v in row) + "}" + (
            "," if n + 1 < len(data["harvest"]) else "")]
    out += ["};", ""]

    foods, food_index = [], {}
    for i in items:
        if not i["food"]:
            continue
        rows = i["food"]
        count = max([m + 1 for m in range(16) if rows[m] != rows[0]], default=1)
        if rows[15] != rows[0]:
            raise SystemExit("food of %s does not settle" % i["name"])
        food_index[i["id"]] = (len(foods), count)
        foods += rows[:count]
    out += ["/* ItemFood.getHealAmount and getSaturationModifier */",
            "typedef struct {", "    int32_t heal;", "    float saturation;", "} Mc47Food;",
            "static const Mc47Food mc47_foods[%d] = {" % len(foods)]
    out += numbers(["{%d, %s}" % (h, c_float(s)) for h, s in foods], 6) + ["};", ""]

    enchantments = data["enchantments"]
    ids = [e["id"] for e in enchantments]
    out += ["typedef struct {", "    uint8_t id, weight, max_level;",
            "    uint32_t together; /* canApplyTogether, one bit for each row */", "} Mc47Enchantment;",
            "static const Mc47Enchantment mc47_enchantments[%d] = {" % len(enchantments)]
    for n, e in enumerate(enchantments):
        out.append("    {%d, %d, %d, 0x%07x}%s /* %s */" % (
            e["id"], e["weight"], e["max_level"], sum(1 << ids.index(o) for o in e["together"]),
            "," if n + 1 < len(enchantments) else "", e["name"].split(".")[1]))
    out += ["};", ""]

    out += ["typedef struct {",
            "    uint8_t known, flags, max_stack;",
            "    uint8_t placed; /* row of mc47_placed_metas */",
            "    uint16_t max_damage;",
            "    int16_t block, soil, container, repair; /* ids, -1 for none */",
            "    int8_t armor;                           /* ItemArmor.armorType, -1 */",
            "    uint8_t use, right_click, finish, block_destroyed, hit, interact, action;",
            "    int32_t duration;",
            "    uint8_t food, food_metas; /* first row of mc47_foods and how many, by damage */",
            "    uint8_t dig, harvest;",
            "    uint16_t ingredient; /* isPotionIngredient, one bit for each damage */",
            "    uint32_t enchant;    /* Enchantment.canApply, one bit for each row */",
            "} Mc47Item;", "",
            "enum { MC47_ITEM_LOW_IDS = %d, MC47_ITEM_RECORDS = %d };" % (LOW_IDS, RECORDS),
            "/* by id; the ids from MC47_ITEM_RECORDS follow the low ones */"]
    slots = {}
    for i in items:
        slot = i["id"] if i["id"] < LOW_IDS else LOW_IDS + i["id"] - RECORDS
        if slot < 0 or slot in slots or i["id"] >= LOW_IDS and i["id"] < RECORDS:
            raise SystemExit("unexpected item id %d" % i["id"])
        if not i["share_tag"]:
            raise SystemExit("%s hides its tag" % i["name"])
        slots[slot] = i
    out.append("static const Mc47Item mc47_items[%d] = {" % (max(slots) + 1))
    for slot in sorted(slots):
        i = slots[slot]
        food, count = food_index.get(i["id"], (0, 0))
        fields = ["1", flag_bits(i, ITEM_FLAGS), str(i["max_stack"]),
                  str(meta_row.get(i["id"], 0)), str(i["max_damage"]),
                  str(i["block"]), str(i["soil"]), str(i["container"]), str(i["repair"]), str(i["armor"])]
        fields += [enum_name(prefix, i[key]) for key, prefix, _, _ in ITEM_CLASSES]
        fields += [enum_name("MC47_ACTION_", i["action"].capitalize()), str(i["duration"]), str(food), str(count),
                   str(i["dig"]), str(i["harvest"]), "0x%x" % sum(1 << m for m in i["ingredient"]),
                   "0x%x" % sum(1 << ids.index(e) for e in i["enchant"])]
        out.append("    [%d] = {%s}, /* %s */" % (slot, ", ".join(fields), i["name"].split(":")[1]))
    out += ["};", ""]

    # Blocks
    out += class_enums(blocks, BLOCK_CLASSES, "Block")
    out += flag_enum("MC47_HAND_", BLOCK_FLAGS)
    out += ["typedef struct {",
            "    float hardness;",
            "    uint8_t default_meta, flags;",
            "    uint8_t clicked, activated, placed, placed_by, place_at, place_side;",
            "    uint16_t replaceable, can_grow; /* isReplaceable and IGrowable.canGrow, one bit by meta */",
            "    int16_t pick[16];        /* getItem by meta, -1 for none */",
            "    uint8_t pick_damage[16]; /* getDamageValue by meta */",
            "} Mc47HandBlock;", "", "static const Mc47HandBlock mc47_hand_blocks[256] = {"]
    for b in blocks:
        picks = [p or [-1, 0] for p in b["pick"]]
        fields = [c_float(b["hardness"]), str(b["default_meta"]), flag_bits(b, BLOCK_FLAGS)]
        fields += [enum_name(prefix, b[key]) for key, prefix, _, _ in BLOCK_CLASSES]
        fields += ["0x%04x" % sum(1 << m for m in b[key]) for key in ("replaceable", "can_grow")]
        fields += ["{%s}" % ", ".join(str(p[n]) for p in picks) for n in range(2)]
        out.append("    [%d] = {%s}, /* %s */" % (b["id"], ", ".join(fields), b["class"]))
    if any(not b["name"].startswith("minecraft:") for b in blocks):
        raise SystemExit("a block is not in the minecraft domain")
    names = {b["id"]: b["name"].split(":")[1] for b in blocks}
    out += ["};", "", "/* Block.blockRegistry, the names without their domain */",
            "enum { MC47_BLOCK_NAMES = %d };" % (max(names) + 1),
            "static const char *const mc47_block_names[MC47_BLOCK_NAMES] = {"]
    out += numbers(['"%s"' % names[i] if i in names else "NULL" for i in range(max(names) + 1)], 6) + ["};", ""]
    others = [i for i in items if i["id"] not in names]
    if any(i["name"].split(":")[1] != names[i["id"]] for i in items if i["id"] in names):
        raise SystemExit("an item and its block have different names")
    out += ["/* Item.itemRegistry, what has no block of its id */",
            "static const struct { int16_t id; const char *name; } mc47_item_names[%d] = {" % len(others)]
    out += ['    {%d, "%s"},' % (i["id"], i["name"].split(":")[1]) for i in others] + ["};", ""]

    # Recipes
    out += ["/* CraftingManager.getRecipeList, in its sorted order */"]
    out += enum("MC47_RECIPE_", "Mc47RecipeKind", RECIPES) + [""]
    out += ["typedef struct {",
            "    uint8_t kind, width, height; /* a shapeless recipe has its size in width */",
            "    int16_t in[9][2];            /* id (0 for none) and damage (32767 for any) */",
            "    int16_t out[3];              /* id, count, damage */",
            "} Mc47Recipe;", "", "static const Mc47Recipe mc47_recipes[%d] = {" % len(data["recipes"])]
    for r in data["recipes"]:
        kind = enum_name("MC47_RECIPE_", r["type"])
        if "in" not in r:
            out.append("    {%s, 0, 0, {{0, 0}}, {0, 0, 0}}," % kind)
            continue
        if r.get("copy_nbt"):
            raise SystemExit("a recipe copies NBT")
        cells = ", ".join("{%d, %d}" % (c[0], c[2]) if c else "{0, 0}" for c in r["in"])
        out.append("    {%s, %d, %d, {%s}, {%s}}," % (
            kind, r.get("width", len(r["in"])), r.get("height", 1), cells, ", ".join(str(v) for v in r["out"])))
    out[-1] = out[-1][:-1]
    out += ["};", "", "/* FurnaceRecipes: what smelts, as id and damage (32767 for any) */",
            "static const int16_t mc47_smelting[%d][2] = {" % len(data["smelting"])]
    out += numbers(["{%d, %d}" % (s["in"][0], s["in"][2]) for s in data["smelting"]], 8) + ["};", ""]

    patterns = data["banner_patterns"]
    out += ["/* TileEntityBanner.EnumBannerPattern: the rows of its recipe, or the item */",
            "typedef struct {", "    char id[4];", "    char rows[10]; /* empty for none */",
            "    int16_t item, damage;", "} Mc47BannerPattern;",
            "static const Mc47BannerPattern mc47_banner_patterns[%d] = {" % len(patterns)]
    out += ["    {\"%s\", \"%s\", %d, %d}%s" % (
        p["id"], "".join(p["rows"]) if p["rows"] else "", p["stack"][0] if p["stack"] else 0,
        p["stack"][2] if p["stack"] else 0, "," if n + 1 < len(patterns) else "") for n, p in enumerate(patterns)]
    out += ["};", "", "/* ItemDye.dyeColors and the sheep colours of RecipesArmorDyes, by damage */",
            "static const int32_t mc47_dye_colors[16] = {"]
    out += numbers([d["firework"] for d in data["dyes"]], 8) + ["};", "static const uint8_t mc47_dye_rgb[16][3] = {"]
    out += numbers(["{%d, %d, %d}" % tuple(d["armor"]) for d in data["dyes"]], 6) + ["};", ""]
    out += ["/* EntityList.entityEggs: one bit for each mob id */", "static const uint8_t mc47_eggs[32] = {"]
    out += numbers([sum(1 << bit for bit in range(8) if byte * 8 + bit in data["eggs"]) for byte in range(32)], 16)
    out += ["};", END]
    return "\n".join(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", type=Path, default=DEFAULT_JSON)
    parser.add_argument("--api-source", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()

    with open(args.json, encoding="utf-8") as f:
        text = generate(json.load(f))
    source = args.api_source.read_text(encoding="utf-8")
    if source.count(BEGIN) != 1 or source.count(END) != 1:
        raise SystemExit("GENERATED-47-ITEM slot not found in %s" % args.api_source)
    head, rest = source.split(BEGIN)
    tail = rest.split(END)[1]
    updated = head + text + tail
    if args.check:
        if updated != source:
            raise SystemExit("%s is stale; run tools/items188_gen.py" % args.api_source)
        return 0
    if updated != source:
        args.api_source.write_text(updated, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
