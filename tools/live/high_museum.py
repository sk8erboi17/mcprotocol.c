#!/usr/bin/env python3
"""A block museum for the HIGH renderer: one exhibit per block state of interest
on a stone-free grass floor, built on a local vanilla 26.3 server so that
`build/high --screenshot` can look at all of it.

    high_museum.py build            start the server (fresh) and build the museum
    high_museum.py spawn X Y Z      set the world spawn to X Y Z and put a barrier
                                    block under it (a new player stands there)
    high_museum.py stop             stop the server

Defaults: port 25582, work directory tools/live/.work/audit-live. The layout is
written to <work dir>/museum_layout.txt: one line per exhibit, "index x z state".

Exhibits: the default state of every block, then every state of the blocks whose
shape depends on their properties (stairs, slabs, fences, walls, panes, doors,
trapdoors, buttons, plates, plants and crops in every age, redstone parts,
rails, candles, snow layers, cauldrons, lichen faces, ...). Exhibits sit on a grid
with a 2 block pitch, 64 per row.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from local_server import LocalServer, ServerError, WORK  # noqa: E402

PORT = 25582
DIRECTORY = WORK / "audit-live"
def _blocks_json() -> Path:
    """reports/blocks.json of the HIGH assets: $HIGH_ASSETS, or ./assets of this checkout
    or of an ancestor (git worktrees live below the main checkout)."""
    import os
    env = os.environ.get("HIGH_ASSETS")
    if env:
        return Path(env) / "reports" / "blocks.json"
    for base in Path(__file__).resolve().parents:
        candidate = base / "assets" / "reports" / "blocks.json"
        if candidate.exists():
            return candidate
    return Path("assets/reports/blocks.json")


BLOCKS = _blocks_json()
FLOOR_Y = -61          # top layer of the flat world's ground
Y = FLOOR_Y + 1        # the exhibits stand here
PER_ROW = 64
PITCH = 2
# water and lava would flow over the museum; the water plants make water; the fire burns
SKIP = {"air", "cave_air", "void_air", "moving_piston", "water", "lava", "piston_head",
        "nether_portal", "fire", "soul_fire", "kelp", "kelp_plant", "seagrass", "tall_seagrass",
        "bubble_column", "lava_cauldron_fluid"}
# every state of these (up to a limit) is an exhibit
ALL_STATES = (
    "oak_stairs", "oak_slab", "oak_fence", "oak_fence_gate", "oak_door", "oak_trapdoor",
    "oak_button", "stone_button", "oak_pressure_plate", "weighted_pressure_plate_light",
    "light_weighted_pressure_plate", "stone_pressure_plate", "glass_pane", "iron_bars",
    "rail", "powered_rail", "detector_rail", "activator_rail", "redstone_torch",
    "redstone_wall_torch", "torch", "wall_torch", "lantern", "candle", "red_candle",
    "candle_cake", "snow", "cauldron", "water_cauldron", "lava_cauldron", "powder_snow_cauldron",
    "composter", "hopper", "brewing_stand", "anvil", "chipped_anvil", "grindstone", "bell",
    "lectern", "wheat", "carrots", "potatoes", "beetroots", "nether_wart", "sweet_berry_bush",
    "cocoa", "melon_stem", "pumpkin_stem", "attached_melon_stem", "torchflower_crop",
    "pitcher_crop", "oak_sapling", "oak_leaves", "birch_leaves", "spruce_leaves", "jungle_leaves",
    "cherry_leaves", "mangrove_leaves", "azalea_leaves", "pale_oak_leaves", "dark_oak_leaves",
    "acacia_leaves", "flowering_azalea_leaves", "vine", "glow_lichen", "sculk_vein",
    "resin_clump", "big_dripleaf", "small_dripleaf", "pointed_dripstone", "cave_vines",
    "cave_vines_plant", "weeping_vines", "twisting_vines", "kelp", "chorus_plant",
    "chorus_flower", "cake", "end_rod", "lightning_rod", "chain", "iron_chain", "ladder",
    "lever", "tripwire_hook", "tripwire", "repeater", "comparator", "observer", "piston",
    "sticky_piston", "dispenser", "dropper", "furnace", "smoker", "blast_furnace",
    "redstone_lamp", "sculk_sensor", "calibrated_sculk_sensor", "sculk_shrieker",
    "sculk_catalyst", "bee_nest", "beehive", "campfire", "soul_campfire", "jack_o_lantern",
    "end_portal_frame", "dragon_egg", "scaffolding", "turtle_egg", "sea_pickle", "pink_petals",
    "wildflowers", "leaf_litter", "bamboo", "bamboo_sapling", "cactus", "sugar_cane",
    "oak_sign", "oak_wall_sign", "oak_hanging_sign", "oak_wall_hanging_sign", "red_bed",
    "white_banner", "white_wall_banner", "skeleton_skull", "skeleton_wall_skull",
    "player_head", "chest", "trapped_chest", "ender_chest", "copper_chest", "shulker_box",
    "decorated_pot", "conduit", "tall_seagrass", "seagrass", "short_grass", "tall_grass",
    "fern", "large_fern", "dandelion", "peony", "lily_pad", "frogspawn", "mud_brick_wall",
    "cobblestone_wall", "crafter", "vault", "trial_spawner", "heavy_core", "creaking_heart",
    "copper_golem_statue", "copper_bulb", "copper_door", "copper_trapdoor", "iron_door",
    "iron_trapdoor", "amethyst_cluster", "small_amethyst_bud", "large_amethyst_bud",
    "medium_amethyst_bud", "budding_amethyst", "stonecutter", "loom", "barrel",
    "chiseled_bookshelf", "decorated_pot", "lodestone", "respawn_anchor", "target",
    "daylight_detector", "mangrove_roots", "muddy_mangrove_roots", "mangrove_propagule",
    "hanging_roots", "spore_blossom", "moss_carpet", "pale_moss_carpet",
    "pale_hanging_moss", "white_carpet", "farmland", "dirt_path", "grass_block", "mycelium",
    "podzol", "glass", "tinted_glass", "white_stained_glass", "ice", "frosted_ice",
    "slime_block", "honey_block", "honeycomb_block", "tnt", "bookshelf", "jukebox",
    "note_block", "noteblock", "spawner", "enchanting_table", "cartography_table",
    "fletching_table", "smithing_table", "crafting_table", "beacon", "structure_block",
    "jigsaw", "command_block", "barrier", "light", "structure_void", "end_gateway",
    "end_portal", "bubble_column", "sea_lantern", "magma_block", "soul_sand", "soul_soil",
)
LIMIT_PER_BLOCK = 12
FAMILY_LIMIT = 2       # blocks that differ only by colour, wood or oxidation: this many
COLORS = ("white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray",
          "light_gray", "cyan", "purple", "blue", "brown", "green", "red", "black")
WOODS = ("oak", "spruce", "birch", "jungle", "acacia", "dark_oak", "mangrove", "cherry",
         "pale_oak", "bamboo", "crimson", "warped")
STONES = ("exposed", "weathered", "oxidized", "waxed", "waxed_exposed", "waxed_weathered",
          "waxed_oxidized", "polished", "cut", "smooth", "chiseled", "mossy", "cracked")


def family(name: str) -> str:
    """The block name without its colour or wood prefix (white_wool -> wool)."""
    for prefix in sorted(COLORS + WOODS + STONES, key=len, reverse=True):
        if name.startswith(prefix + "_"):
            return name[len(prefix) + 1:]
    return name


def state_string(name: str, props: dict[str, str]) -> str:
    if not props:
        return f"minecraft:{name}"
    inner = ",".join(f"{k}={v}" for k, v in props.items())
    return f"minecraft:{name}[{inner}]"


def exhibits() -> list[str]:
    data = json.loads(BLOCKS.read_text())
    out: list[str] = []
    seen_names = set()
    in_family: dict[str, int] = {}
    for full, block in data.items():
        name = full.removeprefix("minecraft:")
        if name in SKIP:
            continue
        default = next((s for s in block["states"] if s.get("default")), block["states"][0])
        if default.get("properties", {}).get("waterlogged") == "true":
            continue
        fam = family(name)
        if fam != name:
            in_family[fam] = in_family.get(fam, 0) + 1
            if in_family[fam] > FAMILY_LIMIT:
                continue
        out.append(state_string(name, default.get("properties", {})))
        seen_names.add(name)
    extra = []
    for name in ALL_STATES:
        block = data.get(f"minecraft:{name}")
        if block is None or name in SKIP:
            continue
        states = block["states"]
        if len(states) > LIMIT_PER_BLOCK:
            step = len(states) // LIMIT_PER_BLOCK + 1
            states = states[::step]
        for st in states:
            if st.get("properties", {}).get("waterlogged") == "true":
                continue      # a waterlogged block feeds water to its neighbours
            s = state_string(name, st.get("properties", {}))
            if s not in out and s not in extra:
                extra.append(s)
    return out + extra


def place(server: LocalServer, index: int, state: str) -> tuple[int, int]:
    x = (index % PER_ROW) * PITCH
    z = -(index // PER_ROW) * PITCH
    server.write_console(f"setblock {x} {Y} {z} {state}")
    return x, z


def build() -> None:
    server = LocalServer(DIRECTORY, PORT)
    server.start(fresh=True)
    server.run("gamerule send_command_feedback false", check=False)
    server.run("gamerule log_admin_commands false", check=False)
    server.run("gamerule spawn_radius 0", check=False)
    server.run("gamerule respawn_radius 0", check=False)
    items = exhibits()
    rows = (len(items) + PER_ROW - 1) // PER_ROW
    x_max = PER_ROW * PITCH
    z_min = -(rows * PITCH)
    # chunks only load near players: force-load the museum
    server.run(f"forceload add -16 {z_min - 16} {x_max + 16} 16", timeout=120)
    server.run(f"fill -8 {FLOOR_Y} {z_min - 8} {x_max + 8} {FLOOR_Y} 8 minecraft:grass_block")
    for tx in range(-8, x_max + 8, 32):
        for tz in range(z_min - 8, 8, 32):
            server.run(f"fill {tx} {Y} {tz} {min(tx + 31, x_max + 8)} {Y + 12} "
                       f"{min(tz + 31, 8)} minecraft:air", timeout=60)
    layout = []
    for index, state in enumerate(items):
        x, z = place(server, index, state)
        layout.append(f"{index} {x} {z} {state}")
        if index % 200 == 199:
            server.run("say museum progress", check=False, timeout=120)
    server.run("say museum built", check=False, timeout=120)
    (DIRECTORY / "museum_layout.txt").write_text("\n".join(layout) + "\n")
    print(f"museum: {len(items)} exhibits, {PER_ROW} per row, {rows} rows, "
          f"x 0..{x_max}, z {z_min}..0, floor y {FLOOR_Y}")


def spawn(x: int, y: int, z: int) -> None:
    server = LocalServer(DIRECTORY, PORT)
    server.run(f"setblock {x} {y - 1} {z} minecraft:barrier")
    server.run(f"setworldspawn {x} {y} {z}")


def main() -> int:
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    try:
        if sys.argv[1] == "build":
            build()
        elif sys.argv[1] == "spawn" and len(sys.argv) == 5:
            spawn(*(int(a) for a in sys.argv[2:5]))
        elif sys.argv[1] == "stop":
            LocalServer(DIRECTORY, PORT).stop()
        else:
            print(__doc__)
            return 2
    except ServerError as err:
        print(f"museum: {err}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
